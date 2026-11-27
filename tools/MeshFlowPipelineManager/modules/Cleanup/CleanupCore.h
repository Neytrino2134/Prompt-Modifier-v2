#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

// File cleanups of asset packs, done by MeshFlow itself (no Blender). The rules are the
// AI Retopo Toolkit's (core/final_cleanup.py): the same categories and the same files that
// are never touched - !SourceFiles, numbered source folders (01_ ... 99_), the PNG
// references at the pack root and the working blend. Links and junctions are never followed.
namespace MeshFlow::Cleanup {

struct Item {
    QString path;          // absolute, forward slashes
    QString category;
    bool folder=false;
    qint64 files=1;
    qint64 bytes=0;
    qint64 modified=0;     // ms since epoch, files only
};
struct Scan {
    QString root,current;  // pack folder and working blend
    QString mode;          // TEMP | PHASE2 | ALL
    QList<Item> items;
    QStringList kept;      // temporary items left in place, with the reason
    qint64 files() const;
    qint64 bytes() const;
};

QStringList modes();       // TEMP (finalize a finished pack), PHASE2, ALL (start from scratch)
// Why a mode cannot run on this pack; empty when it can.
QString refusal(const QString& packRoot,const QString& mode);
// What the cleanup would delete. TEMP keeps batch_reports, and Bakes unless deleteBakes
// (the working blend may use the baked images). Nothing is changed.
Scan scanPack(const QString& packRoot,const QString& mode,bool deleteBakes,QString* error);
// {mode, root, blend, files, bytes, categories:[{key,label,files,bytes,keep}], items,
//  item_count, kept, restartable, executed:false}
QJsonObject preview(const Scan& scan);
// Deletes a pack: re-scans, requires the preview's counts, re-checks every item and, after
// a full reset, writes pack.layout.json for an older pack and marks the working blend for a
// scene reset at its next pipeline start. Returns the preview plus {deleted_files,
// deleted_bytes, errors, adopted_layout}.
QJsonObject cleanPack(const QString& packRoot,const QString& mode,bool deleteBakes,qint64 expectFiles,qint64 expectBytes,QString* error);

// Deletes a folder without ever following a link or junction inside it.
bool removeTree(const QString& folder,QStringList& errors);

// --- Backup saves anywhere (Service page) ---------------------------------------------
bool isBackupSave(const QString& fileName);      // *.blendN
bool isAutosave(const QString& fileName);        // *.blendAutosaveN
struct BackupOptions {
    bool backups=true;
    bool autosaves=true;
    bool includeSources=false;                   // also look inside !SourceFiles
};
// Files of these kinds below a folder. progress(folder) may return false to cancel.
QList<Item> findBackups(const QString& root,const BackupOptions& options,
                        const std::function<bool(const QString&)>& progress={});
// Removes one found backup after checking that it still is the same file. Returns why not.
QString removeBackup(const Item& item,bool toRecycleBin);
}
