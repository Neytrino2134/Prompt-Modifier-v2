#pragma once
#include "ArchiveValidator.h"
#include "PackageTypes.h"
#include "core/ToolTypes.h"

namespace MeshFlow::Package {
struct PackageSource {
    QString category;
    QString sourceFolder;
};

struct ArchiveOutcome {
    QString category;
    QString archivePath;
    QString status;           // "Built" | "Failed" | "Skipped" | "Cancelled"
    qint64 files=0;
    qint64 sourceBytes=0;
    qint64 archiveBytes=0;
    QStringList warnings;
    QStringList errors;
    QJsonObject validation;
    QStringList infoFiles;    // info JSON files copied to the output next to the archive
    QJsonObject toJson() const;
};

struct BuildOutcome {
    QList<ArchiveOutcome> archives;
    bool cancelled=false;
    QStringList errors;       // build-level problems (bad settings, name clashes)
    int built() const;
    int failed() const;
    QJsonObject toJson() const;
};

// Builds one archive per package. For every archive:
//   collect files -> write <name>.<random>.meshflow-partial next to the target ->
//   validate the partial file (opens, CRC, structure, no temp files, no Output) ->
//   move it to the final name (replacing an existing archive only when allowed).
// Source files are opened read-only. On cancel or failure only the partial files
// this job created are removed.
class PackageBuildJob {
public:
    static BuildOutcome run(const BuildSettings& settings,const QList<PackageSource>& packages,ToolContext& context);
};
}
