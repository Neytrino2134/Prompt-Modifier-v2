#include "ListingPresets.h"
#include "FabPublisher.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace MeshFlow::Market {
namespace {
constexpr int kHistoryLimit=50;
QString clean(const QString& path) {return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
QJsonObject readJson(const QString& path) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
bool writeJson(const QString& path,const QJsonObject& value,QString* error) {
    if(!QDir().mkpath(QFileInfo(path).absolutePath())) {if(error)*error=QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(QFileInfo(path).absolutePath()));return false;}
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(value).toJson(QJsonDocument::Indented))<0 || !file.commit()) {
        if(error)*error=QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(path));
        return false;
    }
    return true;
}
QString indexPath() {return presetsRoot()+QStringLiteral("/index.json");}
}

QString presetsRoot() {
    const QString custom=QSettings().value(QStringLiteral("marketplace/presets_root")).toString().trimmed();
    if(!custom.isEmpty())return QDir::cleanPath(custom);
    return QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)+QStringLiteral("/MeshFlow/FabPresets"));
}

QString presetFolder(const QString& packRoot) {
    const QString root=clean(packRoot);
    return root.isEmpty()?QString():presetsRoot()+QLatin1Char('/')+QFileInfo(root).fileName();
}

QJsonObject loadLatestPreset(const QString& packRoot,QString* source,QDateTime* savedAt) {
    if(source)source->clear();
    const QString folder=presetFolder(packRoot);
    if(folder.isEmpty())return {};
    const QString latest=folder+QStringLiteral("/latest.json");
    auto manifest=readJson(latest);
    if(!manifest.isEmpty()) {
        if(source)*source=QStringLiteral("preset");
        if(savedAt)*savedAt=QFileInfo(latest).lastModified();
        return manifest;
    }
    // First use for this pack: take over the pack's own listing data.
    const QString packCopy=listingDataPath(packRoot);
    manifest=readJson(packCopy);
    if(manifest.isEmpty())return {};
    QString error;
    savePreset(packRoot,manifest,QStringLiteral("imported"),&error);
    if(source)*source=QStringLiteral("pack");
    if(savedAt)*savedAt=QFileInfo(packCopy).lastModified();
    return manifest;
}

bool savePreset(const QString& packRoot,const QJsonObject& manifest,const QString& kind,QString* error) {
    const QString root=clean(packRoot);
    const QString folder=presetFolder(root);
    if(folder.isEmpty() || manifest.isEmpty()) {if(error)*error=QStringLiteral("No pack or empty preset.");return false;}
    if(!writeJson(folder+QStringLiteral("/latest.json"),manifest,error))return false;
    auto meta=readJson(folder+QStringLiteral("/meta.json"));
    meta.insert("pack_root",QDir::toNativeSeparators(root));
    meta.insert("updated_at",QDateTime::currentDateTime().toString(Qt::ISODate));
    const QString listing=loadUploadState(root).value("listing_id").toString();
    if(!listing.isEmpty())meta.insert("listing_id",listing);
    writeJson(folder+QStringLiteral("/meta.json"),meta,nullptr);
    if(!listing.isEmpty())rememberListing(listing,root);
    // The fill step reads the pack copy.
    if(QFileInfo(root).isDir() && !writeJson(listingDataPath(root),manifest,error))return false;
    if(kind==QLatin1String("autosave"))return true;
    const QString stamp=QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
    if(!writeJson(QStringLiteral("%1/history/%2_%3.json").arg(folder,stamp,kind),manifest,error))return false;
    const auto history=QDir(folder+QStringLiteral("/history")).entryInfoList({"*.json"},QDir::Files,QDir::Name|QDir::Reversed);
    for(int i=kHistoryLimit;i<history.size();++i)QFile::remove(history.at(i).absoluteFilePath());
    return true;
}

QList<PresetVersion> presetHistory(const QString& packRoot) {
    QList<PresetVersion> versions;
    const QString folder=presetFolder(packRoot);
    if(folder.isEmpty())return versions;
    for(const auto& f:QDir(folder+QStringLiteral("/history")).entryInfoList({"*.json"},QDir::Files,QDir::Name|QDir::Reversed)) {
        const QString base=f.completeBaseName();   // 2026-11-25_11-02-33_saved
        PresetVersion v;
        v.file=f.absoluteFilePath();
        v.at=QDateTime::fromString(base.left(19),QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
        if(!v.at.isValid())v.at=f.lastModified();
        v.kind=base.mid(20);
        versions<<v;
    }
    return versions;
}

QJsonObject loadPresetFile(const QString& file) {return readJson(file);}

void rememberListing(const QString& listingId,const QString& packRoot) {
    if(listingId.trimmed().isEmpty() || clean(packRoot).isEmpty())return;
    auto index=readJson(indexPath());
    const QString pack=QDir::toNativeSeparators(clean(packRoot));
    if(index.value(listingId).toString()==pack)return;
    index.insert(listingId,pack);
    writeJson(indexPath(),index,nullptr);
}

QString packForListing(const QString& listingId) {
    if(listingId.trimmed().isEmpty())return {};
    const QString pack=readJson(indexPath()).value(listingId).toString();
    if(!pack.isEmpty() && QFileInfo(pack).isDir())return QDir::cleanPath(QDir::fromNativeSeparators(pack));
    // Not indexed yet: the packs MeshFlow has presets for know their listing.
    for(const auto& f:QDir(presetsRoot()).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot)) {
        const auto meta=readJson(f.absoluteFilePath()+QStringLiteral("/meta.json"));
        const QString root=QDir::fromNativeSeparators(meta.value("pack_root").toString());
        if(root.isEmpty() || !QFileInfo(root).isDir())continue;
        if(meta.value("listing_id").toString()==listingId || loadUploadState(root).value("listing_id").toString()==listingId) {
            rememberListing(listingId,root);
            return QDir::cleanPath(root);
        }
    }
    return {};
}
}
