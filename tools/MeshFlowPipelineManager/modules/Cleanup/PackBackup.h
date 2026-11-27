#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <functional>

// Removing a whole pack folder, with a backup it can be restored from.
// A backup is <backups>/<stamp>_<pack>/ with backup.json and the pack in "pack/".
// On the same drive the folder is moved; on another one it is copied, verified file by
// file and only then removed from its place. Links and junctions are never followed.
namespace MeshFlow::Cleanup {

struct BackupSettings {
    QString folder;             // default: <home>/MeshFlow Backups
    bool enabled=true;          // back a pack up before deleting it
    static BackupSettings load();   // QSettings "backups/..."
    void save() const;
    static QString defaultFolder();
};

// Files and bytes below a folder.
struct Size {qint64 files=0,bytes=0;};
Size folderSize(const QString& folder);

// Why this folder must not be removed as a pack; empty when it may.
QString packRemovalRefusal(const QString& packRoot,const QString& library,const QString& backupFolder);

// progress(done bytes, current file) returns false to cancel a copy.
using Progress=std::function<bool(qint64,const QString&)>;

// {pack, root, files, bytes, backup (folder, empty without one), errors}
QJsonObject removePack(const QString& packRoot,const QString& backupFolder,bool backup,const QJsonObject& record,
                       const Progress& progress,QString* error);
// [{id, path, pack, root, deleted_at, files, bytes, assets, publication, complete,
//   restorable, why}] newest first
QJsonArray listBackups(const QString& backupFolder);
// Moves the pack back to where it was; the backup entry goes. {pack, root}
QJsonObject restorePack(const QString& backupFolder,const QString& id,const Progress& progress,QString* error);
// Deletes one backup for good.
bool removeBackupEntry(const QString& backupFolder,const QString& id,QString* error);
}
