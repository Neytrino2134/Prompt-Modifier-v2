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

// Pack folders of a library folder: sub-folders with a number in front or pipeline folders.
QStringList findPacks(const QString& libraryFolder);

// {pack, root, index, created_at, assets, assets_source, meshes, listing_id, title,
//  stages:{<id>:{state: none|partial|done, seconds (null = not measured), runs, last_at, detail}},
//  publication:{status, source: auto|manual, submitted_at, published_at}, excluded, notes,
//  machine_seconds, first_activity, last_activity}
QJsonObject inspectPack(const QString& packRoot);
}
