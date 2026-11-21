#pragma once
#include "ExclusionRules.h"
#include "PackageTypes.h"
#include <QMap>
#include <atomic>
#include <optional>

namespace MeshFlow::Package {
struct FileEntry {
    QString absolutePath;
    QString relativePath;   // relative to the category folder, '/' separated
    qint64 size=0;
};

struct CollectResult {
    QList<FileEntry> files;
    QStringList emptyFolders; // relative paths of folders with nothing in them, kept as folder entries
    qint64 excludedCount=0;
    qint64 otherCategoryCount=0; // files of another category sharing the folder (!Blend)
    QStringList skipped;     // links and unreadable folders, for the log
    bool cancelled=false;
};

class PackageScanner {
public:
    // overrides: category key -> folder chosen by the user. includeCategories: preset
    // selection (nullopt = every found category).
    static ScanResult scan(const BuildSettings& settings,const QMap<QString,QString>& overrides={},
                           const std::optional<QStringList>& includeCategories=std::nullopt,const std::atomic_bool* cancel=nullptr);
    static QString findCategoryFolder(const QString& projectRoot,const Category& category);
    // Newest <Asset>_<kind>_<yyyy-MM-dd_HH-mm-ss> folder under finalProject that holds the
    // category's ZIP (date and time from the folder name). Empty when there is none.
    static QString latestExportFolder(const QString& finalProject,const Category& category);
    // MeshFlow when the root holds !Blend, !Unreal or !ZBrush.
    static Layout detectLayout(const QString& projectRoot);
    static ExclusionRules rulesFor(const QString& categoryKey,const QString& categoryFolder,const BuildSettings& settings);
    // Every file of the category folder that goes into the archive. Never descends
    // into the output folder, links or excluded directories.
    static CollectResult collectFiles(const QString& categoryFolder,const QString& categoryKey,
                                      const BuildSettings& settings,const std::atomic_bool* cancel=nullptr);
    static QString defaultOutputDirectory(const QString& projectRoot);
    static bool samePath(const QString& a,const QString& b);
    static bool isInside(const QString& path,const QString& folder);
private:
    // Notes about !Renders / !SourceFiles, unused parts of !Unreal and !ZBrush, and !ZBrush/Mesh.
    static void describePackFolders(ScanResult& result);
};
}
