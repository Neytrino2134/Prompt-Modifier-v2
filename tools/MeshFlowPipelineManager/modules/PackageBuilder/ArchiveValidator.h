#pragma once
#include "ExclusionRules.h"
#include <QJsonObject>
#include <QStringList>
#include <atomic>
#include <optional>

namespace MeshFlow::Package {
struct ValidationExpectations {
    QStringList expectedEntries;        // exact file entry names; empty = not checked
    QString rootFolder;                 // every entry must start with "<rootFolder>/"; empty = not checked
    QStringList forbiddenPrefixes;      // e.g. the output folder relative to the archive root
    QStringList forbiddenFolderNames;   // folder names forbidden in the first two levels ("Output")
    std::optional<ExclusionRules> temporaryRules; // files that must not be inside
    qint64 largeArchiveBytes=0;         // > 0: warn above this archive size
};

struct ValidationReport {
    QString archive;
    bool ok=false;
    bool cancelled=false;
    qint64 fileEntries=0;
    qint64 folderEntries=0;
    qint64 uncompressedBytes=0;
    qint64 archiveBytes=0;
    QStringList errors;
    QStringList warnings;
    QJsonObject toJson() const;
};

// Opens the archive with minizip-ng and reads every entry to the end: minizip checks
// the CRC-32 of each entry when it is closed, so a damaged archive is reported here.
class ArchiveValidator {
public:
    static ValidationReport validate(const QString& archivePath,const ValidationExpectations& expectations={},
                                     const std::atomic_bool* cancel=nullptr);
};
}
