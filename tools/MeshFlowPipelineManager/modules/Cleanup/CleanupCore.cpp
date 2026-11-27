#include "CleanupCore.h"
#include "modules/BlenderProcessing/RetopoBridge.h"
#include "modules/Projects/PackInspector.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace MeshFlow::Cleanup {
namespace {
const auto kInsensitive=QRegularExpression::CaseInsensitiveOption;
bool matches(const QString& text,const char* pattern) {
    return QRegularExpression(QString::fromLatin1(pattern),kInsensitive).match(text).hasMatch();
}
bool isBlend(const QString& name) {return name.endsWith(QLatin1String(".blend"),Qt::CaseInsensitive);}
bool isLink(const QFileInfo& info) {return info.isSymbolicLink() || info.isJunction() || info.isShortcut();}
bool same(const QString& a,const QString& b) {return QDir::cleanPath(a).compare(QDir::cleanPath(b),Qt::CaseInsensitive)==0;}
QFileInfoList entries(const QString& folder) {
    return QDir(folder).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System,QDir::Name);
}
// !SourceFiles, numbered source folders and the references at the pack root stay.
bool isProtected(const QString& root,const QFileInfo& info) {
    auto parts=QDir(root).relativeFilePath(info.absoluteFilePath()).split('/');
    if(!info.isDir())parts.removeLast();
    for(const auto& part:std::as_const(parts))
        if(part.compare(QLatin1String("!SourceFiles"),Qt::CaseInsensitive)==0 || matches(part,R"(^\d{2}_)"))return true;
    return !info.isDir() && same(info.absolutePath(),root) && info.suffix().compare(QLatin1String("png"),Qt::CaseInsensitive)==0;
}
// Files and bytes below a folder, links not followed.
void totals(const QString& folder,qint64& files,qint64& bytes) {
    for(const auto& info:entries(folder)) {
        if(isLink(info))continue;
        if(info.isDir())totals(info.absoluteFilePath(),files,bytes);
        else {++files;bytes+=info.size();}
    }
}
bool containsSources(const QString& folder) {
    for(const auto& info:entries(folder)) {
        if(!info.isDir() || isLink(info))continue;
        if(info.fileName().compare(QLatin1String("!SourceFiles"),Qt::CaseInsensitive)==0 || containsSources(info.absoluteFilePath()))return true;
    }
    return false;
}
bool removeFile(const QString& path) {
    if(QFile::remove(path))return true;
    QFile file(path);
    file.setPermissions(file.permissions()|QFileDevice::WriteOwner|QFileDevice::WriteUser);
    return file.remove();
}
QString absoluteRoot(const QString& packRoot) {return QDir::cleanPath(QFileInfo(packRoot.trimmed()).absoluteFilePath());}
// A drive or a top-level folder is never a pack.
bool safeRoot(const QString& root) {
    const QFileInfo info(root);
    return info.isAbsolute() && info.isDir() && !isLink(info) && QDir::cleanPath(root).split('/',Qt::SkipEmptyParts).size()>=3;
}
QList<QPair<QString,QString>> categories(const QString& mode) {
    if(mode==QLatin1String("TEMP"))
        return {{"backup","Backup saves (.blendN / Autosave)"},{"blend_beside","Other .blend beside the working file"},
                {"blend_other","Other .blend in other folders"},{"temp_folder","Temporary folders (Bakes)"}};
    return {{"final_folder","! folders (!Blend, !Unreal, !Unity, !Renders, !ZBrush ...)"},{"textures","Textures folders"},
            {"temp_folder","Bakes / batch_reports folders"},{"blend_beside","Other .blend beside the working file"},
            {"blend_other","Other .blend in other folders"},{"backup","Backup saves (.blendN / Autosave)"},{"manifest","Import manifest"}};
}
bool keptCategory(const QString& mode,const QString& key) {
    // Clear Phase 2 Files keeps the Phase 1 results.
    if(mode==QLatin1String("PHASE2"))return QStringList{"temp_folder","blend_beside","blend_other","backup","manifest"}.contains(key);
    return false;
}
void addFile(Scan& scan,const QString& category,const QFileInfo& info) {
    scan.items<<Item{info.absoluteFilePath(),category,false,1,info.size(),info.lastModified().toMSecsSinceEpoch()};
}
void addFolder(Scan& scan,const QString& category,const QFileInfo& info) {
    Item item{info.absoluteFilePath(),category,true,0,0,0};
    totals(item.path,item.files,item.bytes);
    scan.items<<item;
}
// Scan and Clear Temp Files of a finished pack.
void scanTemp(Scan& scan,const QString& folder,bool deleteBakes) {
    const bool top=same(folder,scan.root);
    const bool final=!top && QDir(scan.root).relativeFilePath(folder).split('/').filter(QRegularExpression("^!")).size()>0;
    for(const auto& info:entries(folder)) {
        const QString name=info.fileName(),lower=name.toLower();
        if(isLink(info) || isProtected(scan.root,info))continue;
        if(info.isDir()) {
            if(lower==QLatin1String("textures"))continue;
            if((lower==QLatin1String("bakes") || lower==QLatin1String("batch_reports")) && !final) {
                // The reports are the record of the finished run.
                if(lower==QLatin1String("batch_reports"))continue;
                if(deleteBakes)addFolder(scan,"temp_folder",info);
                else scan.kept<<QStringLiteral("%1 - the working blend may use its images").arg(QDir(scan.root).relativeFilePath(info.absoluteFilePath()));
                continue;
            }
            scanTemp(scan,info.absoluteFilePath(),deleteBakes);
        } else if(isBackupSave(name) || isAutosave(name)) {
            addFile(scan,"backup",info);
        } else if(isBlend(name) && !same(info.absoluteFilePath(),scan.current)) {
            if(top)addFile(scan,"blend_beside",info);
            else if(!final && !name.startsWith('!'))addFile(scan,"blend_other",info);
        }
    }
}
// Clear Phase 2 Files and Start from Scratch.
void scanReset(Scan& scan,const QString& folder) {
    const auto add=[&scan](const QString& category,const QFileInfo& info) {
        if(keptCategory(scan.mode,category))return;
        if(info.isDir())addFolder(scan,category,info);else addFile(scan,category,info);
    };
    const bool top=same(folder,scan.root);
    for(const auto& info:entries(folder)) {
        const QString name=info.fileName(),lower=name.toLower();
        if(isLink(info) || isProtected(scan.root,info))continue;
        if(info.isDir()) {
            if(name.startsWith('!'))add("final_folder",info);
            else if(lower==QLatin1String("textures"))add("textures",info);
            else if(lower==QLatin1String("bakes") || lower==QLatin1String("batch_reports"))add("temp_folder",info);
            else scanReset(scan,info.absoluteFilePath());
        } else if(!same(info.absoluteFilePath(),scan.current)) {
            if(isBackupSave(name) || isAutosave(name))add("backup",info);
            else if(isBlend(name))add(top?"blend_beside":"blend_other",info);
        }
    }
}
bool prepared(const QString& root) {return QFileInfo(root+"/pack.layout.json").isFile();}
bool restartable(const Scan& scan) {
    return prepared(scan.root) || QFileInfo(scan.current).fileName().compare(QFileInfo(scan.root).fileName()+".blend",Qt::CaseInsensitive)==0;
}
}

// Deletes a folder without ever following a link or junction inside it.
bool removeTree(const QString& folder,QStringList& errors) {
    bool ok=true;
    for(const auto& info:entries(folder)) {
        const QString path=info.absoluteFilePath();
        if(info.isDir() && isLink(info)) {
#ifdef Q_OS_WIN
            const bool removed=RemoveDirectoryW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(path).utf16()));
#else
            const bool removed=QFile::remove(path);
#endif
            if(!removed) {errors<<QStringLiteral("Cannot remove the link %1").arg(path);ok=false;}
        } else if(info.isDir()) {
            ok=removeTree(path,errors) && ok;
        } else if(!removeFile(path)) {
            errors<<QStringLiteral("Cannot delete %1 (is it open?)").arg(QDir::toNativeSeparators(path));
            ok=false;
        }
    }
    if(ok && !QDir().rmdir(folder)) {errors<<QStringLiteral("Cannot remove the folder %1").arg(QDir::toNativeSeparators(folder));ok=false;}
    return ok;
}
qint64 Scan::files() const {qint64 n=0;for(const auto& i:items)n+=i.files;return n;}
qint64 Scan::bytes() const {qint64 n=0;for(const auto& i:items)n+=i.bytes;return n;}

QStringList modes() {return {"TEMP","PHASE2","ALL"};}
bool isBackupSave(const QString& name) {return matches(name,R"(\.blend\d+$)");}
bool isAutosave(const QString& name) {return matches(name,R"(\.blendautosave\d*$)");}

QString refusal(const QString& packRoot,const QString& mode) {
    const QString root=absoluteRoot(packRoot);
    if(!modes().contains(mode))return QStringLiteral("mode must be TEMP, PHASE2 or ALL");
    if(packRoot.trimmed().isEmpty() || !safeRoot(root))return QStringLiteral("Choose an asset pack folder (not a drive or a top-level folder).");
    if(Blender::packBlendFile(root,Blender::defaultAssetName(root)).isEmpty())return QStringLiteral("The pack has no working .blend file.");
    if(mode==QLatin1String("TEMP"))
        return Projects::blenderPhases(root).value("finished").toBool()
            ?QString():QStringLiteral("Only a finished pack can be finalized (Phase 2 is not finished).");
    const QDir sources(root+"/!SourceFiles");
    if(!sources.exists() || isLink(QFileInfo(sources.absolutePath())) || sources.isEmpty())
        return QStringLiteral("A reset needs the sources in !SourceFiles; this pack has none.");
    // A misspelled source folder such as "!SoucreFiles" would count as an output "!" folder.
    for(const auto& info:entries(root))
        if(info.isDir() && matches(info.fileName(),R"(^!so\w*files?$)") && info.fileName().compare(QLatin1String("!SourceFiles"),Qt::CaseInsensitive)!=0)
            return QStringLiteral("A reset would delete the folder %1; move its sources to !SourceFiles first.").arg(info.fileName());
    return {};
}

Scan scanPack(const QString& packRoot,const QString& mode,bool deleteBakes,QString* error) {
    Scan scan;
    scan.root=absoluteRoot(packRoot);
    scan.mode=mode;
    if(const auto why=refusal(packRoot,mode);!why.isEmpty()) {
        if(error)*error=why;
        return scan;
    }
    scan.current=QDir::cleanPath(QDir::fromNativeSeparators(Blender::packBlendFile(scan.root,Blender::defaultAssetName(scan.root))));
    if(mode==QLatin1String("TEMP"))scanTemp(scan,scan.root,deleteBakes);
    else {
        scanReset(scan,scan.root);
        // The import manifest makes the pipeline refuse a new start.
        const QFileInfo manifest(scan.root+'/'+QFileInfo(scan.current).completeBaseName()+"_import_manifest.json");
        if(mode==QLatin1String("ALL") && manifest.isFile() && !isLink(manifest))addFile(scan,"manifest",manifest);
    }
    return scan;
}

QJsonObject preview(const Scan& scan) {
    QJsonArray list;
    for(const auto& category:categories(scan.mode)) {
        qint64 files=0,bytes=0;
        for(const auto& item:scan.items)if(item.category==category.first) {files+=item.files;bytes+=item.bytes;}
        list.append(QJsonObject{{"key",category.first},{"label",category.second},{"files",files},{"bytes",bytes},
                                {"keep",keptCategory(scan.mode,category.first)}});
    }
    QStringList names;
    for(const auto& item:scan.items)names<<QDir(scan.root).relativeFilePath(item.path)+(item.folder?"/":"");
    names.sort(Qt::CaseInsensitive);
    return {{"mode",scan.mode},{"executed",false},{"root",scan.root},{"blend",scan.current},{"files",scan.files()},{"bytes",scan.bytes()},
            {"categories",list},{"items",QJsonArray::fromStringList(names.mid(0,200))},{"item_count",int(names.size())},
            {"kept",QJsonArray::fromStringList(scan.kept)},{"restartable",scan.mode==QLatin1String("ALL") && restartable(scan)}};
}

QJsonObject cleanPack(const QString& packRoot,const QString& mode,bool deleteBakes,qint64 expectFiles,qint64 expectBytes,QString* error) {
    const Scan scan=scanPack(packRoot,mode,deleteBakes,error);
    if(error && !error->isEmpty())return {};
    if(scan.files()!=expectFiles || scan.bytes()!=expectBytes) {
        if(error)*error=QStringLiteral("The pack changed since the preview; preview the cleanup again.");
        return {};
    }
    QJsonObject result=preview(scan);
    // The reports are about to go: keep the measured Blender time for the statistics.
    if(mode==QLatin1String("ALL") && !Projects::keepBlenderTiming(scan.root,error))return {};
    const bool adoptable=mode==QLatin1String("ALL") && !prepared(scan.root) && restartable(scan);
    qint64 deletedFiles=0,deletedBytes=0;
    QStringList errors;
    for(const auto& item:scan.items) {
        const QFileInfo info(item.path);
        // Check again right before deleting: nothing outside the pack, protected or changed.
        if(!QDir::cleanPath(item.path).startsWith(scan.root+'/',Qt::CaseInsensitive) || same(item.path,scan.current)
           || isLink(info) || info.isDir()!=item.folder || isProtected(scan.root,info)) {
            errors<<QStringLiteral("Skipped, no longer safe to delete: %1").arg(QDir::toNativeSeparators(item.path));
            continue;
        }
        if(item.folder) {
            if(containsSources(item.path)) {errors<<QStringLiteral("Contains a !SourceFiles folder: %1").arg(info.fileName());continue;}
            qint64 files=0,bytes=0;
            const bool removed=removeTree(item.path,errors);
            if(!removed)totals(item.path,files,bytes);
            deletedFiles+=item.files-files;
            deletedBytes+=item.bytes-bytes;
        } else {
            if(info.size()!=item.bytes || info.lastModified().toMSecsSinceEpoch()!=item.modified) {
                errors<<QStringLiteral("Changed after scanning: %1").arg(info.fileName());
                continue;
            }
            if(!removeFile(item.path)) {errors<<QStringLiteral("Cannot delete %1 (is it open?)").arg(info.fileName());continue;}
            ++deletedFiles;
            deletedBytes+=item.bytes;
        }
    }
    bool adopted=false;
    if(mode!=QLatin1String("TEMP") && errors.isEmpty()) {
        if(adoptable) {
            QSaveFile layout(scan.root+"/pack.layout.json");
            const QJsonObject data{{"version",1},{"blend",QFileInfo(scan.current).fileName()},{"source_dir","!SourceFiles"},{"moves",QJsonArray{}}};
            adopted=layout.open(QIODevice::WriteOnly) && layout.write(QJsonDocument(data).toJson(QJsonDocument::Indented))>0 && layout.commit();
            if(!adopted)errors<<QStringLiteral("Cannot write pack.layout.json");
        }
        // The blend still holds the old asset collections: Blender removes them at the next start.
        if(mode==QLatin1String("ALL")) {
            auto project=Projects::loadProjectFile(scan.root);
            project.insert("scene_reset_pending",true);
            QString why;
            if(!Projects::saveProjectFile(scan.root,project,&why))errors<<why;
        }
    }
    result.insert("executed",true);
    result.insert("deleted_files",deletedFiles);
    result.insert("deleted_bytes",deletedBytes);
    result.insert("errors",QJsonArray::fromStringList(errors));
    result.insert("adopted_layout",adopted);
    return result;
}

QList<Item> findBackups(const QString& root,const BackupOptions& options,const std::function<bool(const QString&)>& progress) {
    QList<Item> found;
    QStringList pending{absoluteRoot(root)};
    if(root.trimmed().isEmpty() || !QFileInfo(pending.first()).isDir())return found;
    while(!pending.isEmpty()) {
        const QString folder=pending.takeLast();
        if(progress && !progress(folder))break;
        for(const auto& info:entries(folder)) {
            if(isLink(info))continue;
            if(info.isDir()) {
                if(options.includeSources || info.fileName().compare(QLatin1String("!SourceFiles"),Qt::CaseInsensitive)!=0)
                    pending<<info.absoluteFilePath();
                continue;
            }
            const bool backup=options.backups && isBackupSave(info.fileName());
            const bool autosave=options.autosaves && isAutosave(info.fileName());
            if(backup || autosave)
                found<<Item{info.absoluteFilePath(),backup?"blendN":"autosave",false,1,info.size(),info.lastModified().toMSecsSinceEpoch()};
        }
    }
    std::sort(found.begin(),found.end(),[](const Item& a,const Item& b){return a.path.compare(b.path,Qt::CaseInsensitive)<0;});
    return found;
}

QString removeBackup(const Item& item,bool toRecycleBin) {
    const QFileInfo info(item.path);
    const QString name=QDir::toNativeSeparators(item.path);
    if(!isBackupSave(info.fileName()) && !isAutosave(info.fileName()))return QStringLiteral("Not a backup save: %1").arg(name);
    if(!info.isFile() || isLink(info))return QStringLiteral("Not found: %1").arg(name);
    if(info.size()!=item.bytes || info.lastModified().toMSecsSinceEpoch()!=item.modified)
        return QStringLiteral("Changed after scanning: %1").arg(name);
    if(toRecycleBin)return QFile::moveToTrash(item.path)?QString():QStringLiteral("Cannot move to the Recycle Bin: %1").arg(name);
    return removeFile(item.path)?QString():QStringLiteral("Cannot delete %1 (is it open?)").arg(name);
}
}
