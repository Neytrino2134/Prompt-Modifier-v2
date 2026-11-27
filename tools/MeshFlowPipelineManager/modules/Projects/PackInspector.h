#pragma once
#include <QJsonObject>
#include <QString>
#include <QStringList>

// Reads one asset pack folder: which pipeline stages are done, how long the measured ones
// took, how many unique assets it holds and where its Fab listing stands. Never writes.
namespace MeshFlow::Projects {

// Stage ids in pipeline order: prepare, blender, zbrush, unreal, uefn, package, media,
// listing, draft.
const QStringList& stageIds();
QString stageTitle(const QString& id);
// Publication states: none, draft, in_review, published, rejected.
const QStringList& publicationStates();
QString publicationTitle(const QString& state);

// <pack>/meshflow.project.json: what MeshFlow and the user know beyond the artifacts.
QString projectFilePath(const QString& packRoot);
QJsonObject loadProjectFile(const QString& packRoot);
bool saveProjectFile(const QString& packRoot,const QJsonObject& data,QString* error);

// Where the two Blender phases of a pack stand (manifests: !Blend/MeshInfo_BlendGenerated.json
// is Phase 1, MeshInfo_BlendFinal.json is Phase 2):
// {phase1, phase2: none|partial|failed|done, finished, finalized_at, summary,
//  sources:{blender, meshflow, manifest}, check: ""|verified|problems, problems}.
// Reports in batch_reports (the toolkit's and MeshFlow's own) are the primary source; the
// !Blend manifests confirm them and stand alone for packs without reports.
// "finished" means Phase 2 is complete: the pack needs no further Blender run.
QJsonObject blenderPhases(const QString& packRoot);

// Blender time of the pack's reports, kept in meshflow.project.json before a cleanup
// deletes them: {seconds, runs, first_at, last_at}. Empty when there is nothing to keep.
QJsonObject blenderTimingArchive(const QString& packRoot);
// Writes that archive (added to an older one) into the project file. True when there is
// nothing to keep or it was saved.
bool keepBlenderTiming(const QString& packRoot,QString* error);

// Reference pictures of a pack, the cover first: <folder>_REF_NN at the pack root, else
// other root images named "..._Ref", else any root image (a pack not prepared yet), else
// the Fab thumbnail.
QStringList referenceImages(const QString& packRoot);
// Pictures that came with the source meshes: everything below !SourceFiles, or below the
// numbered source folders of a pack not prepared yet. Folder by folder, numbers in order.
QStringList sourceImages(const QString& packRoot,int limit=500);

// Pack folders of a library folder: sub-folders with a number in front or pipeline folders.
QStringList findPacks(const QString& libraryFolder);

// {pack, root, index, created_at, assets, assets_source, meshes, listing_id, title,
//  blender_phases (see above),
//  stages:{<id>:{state: none|partial|done, seconds (null = not measured), runs, last_at, detail}},
//  publication:{status, source: auto|manual, submitted_at, published_at}, excluded, notes,
//  machine_seconds, first_activity, last_activity}
QJsonObject inspectPack(const QString& packRoot);
}
