#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

// Listing presets: the main information of a pack's Fab listing (the FAB Publisher Assistant product
// manifest: title, description, category, tags, prices, AI disclosure), kept by MeshFlow so review
// fixes can be made, saved and filled again pack after pack.
//   <root>/<pack folder>/latest.json        the current preset (autosaved while editing)
//   <root>/<pack folder>/history/<stamp>_<kind>.json   saved, filled and restored versions
//   <root>/<pack folder>/meta.json          pack folder and listing id
//   <root>/index.json                       listing id -> pack folder, to follow the listing open in Chrome
// The latest version is also written to <pack>/Marketplace/FabListing.json, which the fill step loads.
// <root> is Documents/MeshFlow/FabPresets unless "marketplace/presets_root" is set.
namespace MeshFlow::Market {

struct PresetVersion {
    QString file;
    QDateTime at;
    QString kind;   // saved, filled, restored, imported
};

QString presetsRoot();
QString presetFolder(const QString& packRoot);
// The latest preset; when MeshFlow has none yet, the pack's Marketplace/FabListing.json is imported.
// source: "preset", "pack" (imported) or empty when there is nothing.
QJsonObject loadLatestPreset(const QString& packRoot,QString* source=nullptr,QDateTime* savedAt=nullptr);
// kind "autosave" writes latest.json and the pack copy; any other kind also keeps a history version.
bool savePreset(const QString& packRoot,const QJsonObject& manifest,const QString& kind,QString* error);
QList<PresetVersion> presetHistory(const QString& packRoot);   // newest first, at most 50 kept
QJsonObject loadPresetFile(const QString& file);
// Listing id <-> pack folder.
void rememberListing(const QString& listingId,const QString& packRoot);
QString packForListing(const QString& listingId);
}
