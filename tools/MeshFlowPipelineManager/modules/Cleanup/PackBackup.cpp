#include "PackBackup.h"
#include "CleanupCore.h"
#include "modules/Projects/PackInspector.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSettings>
#include <QStorageInfo>

namespace MeshFlow::Cleanup {
namespace {
QString clean(const QString& path) {
    return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(path.trimmed())).absoluteFilePath());
}
bool same(const QString& a,const QString& b) {return a.compare(b,Qt::CaseInsensitive)==0;}
bool inside(const QString& path,const QString& folder) {
    return same(path,folder) || path.startsWith(folder.endsWith('/')?folder:folder+'/',Qt::CaseInsensitive);
}
QString native(const QString& path) {return QDir::toNativeSeparators(path);}
bool isLink(const QFileInfo& info) {return info.isSymbolicLink() || info.isJunction() || info.isShortcut();}
QFileInfoList entries(const QString& folder) {
    return QDir(folder).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System,QDir::Name);
}
// The nearest folder that exists, to ask which drive a path is on.
QStorageInfo volume(QString path) {
    while(!path.isEmpty() && !QFileInfo::exists(path)) {
        const QString up=QFileInfo(path).absolutePath();
        if(up==path)break;
        path=up;
    }
    return QStorageInfo(path);
}
bool sameVolume(const QString& a,const QString& b) {return volume(a).rootPath()==volume(b).rootPath();}

// Copies a folder, keeping modification times (pack stages are dated by them).
bool copyTree(const QString& from,const QString& to,qint64& done,const Progress& progress,QString* error) {
    if(!QDir().mkpath(to)) {*error=QStringLiteral("Cannot create %1").arg(native(to));return false;}
    for(const auto& info:entries(from)) {
        if(isLink(info))continue;
        const QString target=to+'/'+info.fileName();
        if(info.isDir()) {
            if(!copyTree(info.absoluteFilePath(),target,done,progress,error))return false;
            continue;
        }
        if(progress && !progress(done,info.fileName())) {*error=QStringLiteral("Cancelled");return false;}
        if(!QFile::copy(info.absoluteFilePath(),target)) {*error=QStringLiteral("Cannot copy %1").arg(native(info.absoluteFilePath()));return false;}
        QFile copy(target);
        if(copy.open(QIODevice::ReadWrite)) {
            copy.setFileTime(info.lastModified(),QFileDevice::FileModificationTime);
            copy.close();
        }
        if(QFileInfo(target).size()!=info.size()) {*error=QStringLiteral("The copy of %1 is incomplete").arg(native(info.absoluteFilePath()));return false;}
        done+=info.size();
    }
    return true;
}
QJsonObject readManifest(const QString& entry) {
    QFile file(entry+"/backup.json");
    if(!file.open(QIODevice::ReadOnly))return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
bool writeManifest(const QString& entry,const QJsonObject& data) {
    QSaveFile file(entry+"/backup.json");
    return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(data).toJson(QJsonDocument::Indented))>0 && file.commit();
}
// An entry is a direct child of the backup folder with a manifest.
QString entryPath(const QString& backupFolder,const QString& id,QString* error) {
    const QString folder=clean(backupFolder),path=folder+'/'+id;
    if(folder.isEmpty() || id.isEmpty() || id.contains('/') || id.contains('\\') || id==QLatin1String(".") || id==QLatin1String("..")
       || isLink(QFileInfo(path)) || readManifest(path).isEmpty()) {
        if(error)*error=QStringLiteral("No such backup: %1").arg(id);
        return {};
    }
    return path;
}
bool roomFor(const QString& destination,qint64 bytes,QString* error) {
    const auto drive=volume(destination);
    if(drive.isValid() && drive.bytesAvailable()<bytes+512ll*1024*1024) {
        *error=QStringLiteral("Not enough space on %1: %2 GB needed, %3 GB free.").arg(native(drive.rootPath()))
            .arg(bytes/1073741824.0,0,'f',1).arg(drive.bytesAvailable()/1073741824.0,0,'f',1);
        return false;
    }
    return true;
}
}

QString BackupSettings::defaultFolder() {return QDir::homePath()+QStringLiteral("/MeshFlow Backups");}
BackupSettings BackupSettings::load() {
    const QSettings s;
    BackupSettings settings;
    settings.folder=s.value("backups/folder",defaultFolder()).toString();
    if(settings.folder.trimmed().isEmpty())settings.folder=defaultFolder();
    settings.enabled=s.value("backups/enabled",true).toBool();
    return settings;
}
void BackupSettings::save() const {
    QSettings s;
    s.setValue("backups/folder",folder);
    s.setValue("backups/enabled",enabled);
}

Size folderSize(const QString& folder) {
    Size size;
    QStringList pending{folder};
    while(!pending.isEmpty())
        for(const auto& info:entries(pending.takeLast())) {
            if(isLink(info))continue;
            if(info.isDir())pending<<info.absoluteFilePath();
            else {++size.files;size.bytes+=info.size();}
        }
    return size;
}

QString packRemovalRefusal(const QString& packRoot,const QString& library,const QString& backupFolder) {
    const QString root=clean(packRoot),catalog=clean(library),backups=clean(backupFolder);
    const QFileInfo info(root);
    if(root.isEmpty() || !info.isDir())return QStringLiteral("Pack folder not found.");
    if(isLink(info))return QStringLiteral("A link or junction is not removed as a pack.");
    if(root.split('/',Qt::SkipEmptyParts).size()<3)return QStringLiteral("A drive or a top-level folder is never removed.");
    if((!catalog.isEmpty() && inside(catalog,root)) || inside(clean(QDir::homePath()),root))
        return QStringLiteral("This folder holds the pack catalog or your user folder.");
    if(!backups.isEmpty() && (inside(root,backups) || inside(backups,root)))return QStringLiteral("The pack and the backup folder overlap.");
    // Only a folder MeshFlow recognizes as a pack.
    if(!Projects::findPacks(info.absolutePath()).contains(root,Qt::CaseInsensitive))
        return QStringLiteral("This folder does not look like an asset pack.");
    return {};
}

QJsonObject removePack(const QString& packRoot,const QString& backupFolder,bool backup,const QJsonObject& record,
                       const Progress& progress,QString* error) {
    const QString root=clean(packRoot),name=QFileInfo(root).fileName();
    const Size size=folderSize(root);
    QJsonObject result{{"pack",name},{"root",root},{"files",size.files},{"bytes",size.bytes},{"backup",QString()}};
    QStringList errors;
    if(!backup) {
        removeTree(root,errors);
        result.insert("errors",QJsonArray::fromStringList(errors));
        return result;
    }
    const QString folder=clean(backupFolder);
    if(folder.isEmpty() || !QDir().mkpath(folder)) {*error=QStringLiteral("Cannot create the backup folder %1").arg(native(folder));return {};}
    const QString stamp=QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    QString entry=folder+'/'+stamp+'_'+name;
    for(int n=2;QFileInfo::exists(entry);++n)entry=QStringLiteral("%1/%2_%3_%4").arg(folder,stamp,name).arg(n);
    const bool move=sameVolume(root,folder);
    if(!move && !roomFor(folder,size.bytes,error))return {};
    if(!QDir().mkpath(entry)) {*error=QStringLiteral("Cannot create %1").arg(native(entry));return {};}
    const auto publication=record.value("publication").toObject();
    QJsonObject manifest{{"schema",1},{"pack",name},{"root",root},{"deleted_at",QDateTime::currentDateTime().toString(Qt::ISODate)},
                         {"files",size.files},{"bytes",size.bytes},{"assets",record.value("assets")},
                         {"publication",publication.value("status")},{"complete",false}};
    const auto abandon=[&entry,&errors] {QStringList ignored;removeTree(entry,ignored);};
    if(!writeManifest(entry,manifest)) {abandon();*error=QStringLiteral("Cannot write the backup manifest");return {};}
    if(move) {
        // Renaming a folder is atomic: it fails as a whole while a program holds a file.
        if(!QDir().rename(root,entry+"/pack")) {
            abandon();
            *error=QStringLiteral("Cannot move %1. Close Blender, Unreal and Explorer windows that use it.").arg(native(root));
            return {};
        }
    } else {
        qint64 done=0;
        if(!copyTree(root,entry+"/pack",done,progress,error)) {abandon();return {};}
        const Size copied=folderSize(entry+"/pack");
        if(copied.files!=size.files || copied.bytes!=size.bytes) {
            abandon();
            *error=QStringLiteral("The pack changed while it was copied; nothing was deleted.");
            return {};
        }
    }
    manifest.insert("complete",true);
    if(!writeManifest(entry,manifest))errors<<QStringLiteral("The backup manifest could not be completed");
    if(!move)removeTree(root,errors);   // the verified copy exists
    result.insert("backup",entry);
    result.insert("errors",QJsonArray::fromStringList(errors));
    return result;
}

QJsonArray listBackups(const QString& backupFolder) {
    QJsonArray list;
    const auto folders=QDir(clean(backupFolder)).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name|QDir::Reversed);
    if(backupFolder.trimmed().isEmpty())return list;
    for(const auto& folder:folders) {
        if(isLink(folder))continue;
        auto item=readManifest(folder.absoluteFilePath());
        if(item.isEmpty())continue;
        const QString root=item.value("root").toString();
        QString why;
        if(!item.value("complete").toBool() || !QFileInfo(folder.absoluteFilePath()+"/pack").isDir())
            why=QStringLiteral("The backup is incomplete");
        else if(QFileInfo::exists(root))why=QStringLiteral("A folder already exists at the original place");
        item.insert("id",folder.fileName());
        item.insert("path",folder.absoluteFilePath());
        item.insert("restorable",why.isEmpty());
        item.insert("why",why);
        list.append(item);
    }
    return list;
}

QJsonObject restorePack(const QString& backupFolder,const QString& id,const Progress& progress,QString* error) {
    const QString entry=entryPath(backupFolder,id,error);
    if(entry.isEmpty())return {};
    const auto manifest=readManifest(entry);
    const QString root=clean(manifest.value("root").toString()),source=entry+"/pack";
    if(root.isEmpty() || root.split('/',Qt::SkipEmptyParts).size()<3 || !manifest.value("complete").toBool() || !QFileInfo(source).isDir()) {
        *error=QStringLiteral("This backup is incomplete and cannot be restored.");
        return {};
    }
    if(QFileInfo::exists(root)) {*error=QStringLiteral("A folder already exists at %1; nothing was changed.").arg(native(root));return {};}
    if(!QDir().mkpath(QFileInfo(root).absolutePath())) {*error=QStringLiteral("Cannot create the parent folder of %1").arg(native(root));return {};}
    if(sameVolume(source,root)) {
        if(!QDir().rename(source,root)) {*error=QStringLiteral("Cannot move the backup back to %1").arg(native(root));return {};}
    } else {
        const Size size=folderSize(source);
        if(!roomFor(root,size.bytes,error))return {};
        qint64 done=0;
        QStringList ignored;
        if(!copyTree(source,root,done,progress,error)) {removeTree(root,ignored);return {};}
        const Size copied=folderSize(root);
        if(copied.files!=size.files || copied.bytes!=size.bytes) {
            removeTree(root,ignored);
            *error=QStringLiteral("The restored copy does not match the backup; the backup is kept.");
            return {};
        }
    }
    QStringList errors;
    removeTree(entry,errors);
    return {{"pack",manifest.value("pack")},{"root",root},{"errors",QJsonArray::fromStringList(errors)}};
}

bool removeBackupEntry(const QString& backupFolder,const QString& id,QString* error) {
    const QString entry=entryPath(backupFolder,id,error);
    if(entry.isEmpty())return false;
    QStringList errors;
    if(removeTree(entry,errors))return true;
    if(error)*error=errors.join('\n');
    return false;
}
}
