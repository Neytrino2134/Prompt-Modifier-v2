#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

// AI 3D Generation: the Tripo preset of a pack, in the format the FAB Publisher Assistant
// extension saves (version 1):
//   <pack>/<pack folder>-tripo-preset.json
//   {version, folderKey, folder, pathHint, autoExport,
//    assets:[{folder, selected, disabled:[view], files:{view:name|null}, job?:{status, modelId?, file?}}]}
// job.status: submitting (Create pressed, id unknown) -> submitted -> generated -> exported.
namespace MeshFlow::Tripo {

const QStringList& views();                      // front, back, left, right
const QStringList& models();                     // Studio's AI models, newest first
QString presetPath(const QString& packRoot);
// "Meteorite_Rocks_001_2x2" -> "Meteorite_Rocks_001": the name of the asset's model file.
QString modelStem(const QString& assetName);
// The model of an asset folder (<stem>.glb/.fbx/...); empty when there is none.
QString assetModel(const QString& assetFolder,const QString& assetName);
// Asset folders of <pack>/!SourceFiles (or the pack) holding view images, as preset rows.
// The numbered images _001.._004 are front, back, left, right; _000 is the sheet preview.
QJsonArray scanAssets(const QString& packRoot);
QJsonObject newPreset(const QString& packRoot);
// The stored preset; without a file a new one built from the folders (exists=false).
QJsonObject loadPreset(const QString& packRoot,QString* error,bool* exists=nullptr);
bool savePreset(const QString& packRoot,const QJsonObject& preset,QString* error);
// The preset with what is on disk: {path, exists, folder, auto_export, counts:{...},
// assets:[{folder,name,path,sheet,selected,status,problem,job,model,images[],views:{view:{file,path,enabled}}}]}.
// status: missing_files, ready, submitting, submitted, generated, exported.
QJsonObject describePreset(const QString& packRoot,const QJsonObject& preset,bool exists);
// Changes: assets[] (names or folders; empty = all, only for selected), selected, view + file (a name in the
// asset folder, "" clears) | import_file (absolute, copied in) | enabled, swap[2 views], model_id (of a job
// checked in Studio), auto_export, path_hint, rescan (adds new asset folders, drops vanished ones without a job).
bool editPreset(const QString& packRoot,QJsonObject& preset,const QJsonObject& changes,QString* error);
// Index of the asset called (or stored in) `name`; -1 when there is none or several.
int assetIndex(const QJsonObject& preset,const QString& name);
// Takes over the jobs of the panel's queue state; a job never goes back or disappears.
int mergeJobs(QJsonObject& preset,const QJsonArray& queueAssets);
// Where a download is now: the saved path, or the folder a download sorter moved it to (a subfolder
// of the download folder, or a destination of Prompt Modifier 2's sorter). Empty when it is nowhere.
QString findDownload(const QString& saved);
// Moves the exported models Chrome saved elsewhere into their asset folders as <stem>.<ext>.
// Returns the imported files; nothing is overwritten.
QStringList importDownloads(const QString& packRoot,QJsonObject& preset,QStringList* problems=nullptr);
// Moves one downloaded file into `folder` as <name>.<ext> (numbered when taken); empty on failure.
QString moveModel(const QString& source,const QString& folder,const QString& name,QString* error);
}
