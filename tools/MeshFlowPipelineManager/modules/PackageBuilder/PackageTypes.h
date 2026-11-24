#pragma once
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace MeshFlow::Package {

// Two project layouts are recognised:
//  - classic:  root folders Blender, ZBrush, FBX, GLB, Unreal, Previews;
//  - MeshFlow: the AI Retopo Toolkit pack with "!" folders — !Blend (Generated.N.blend
//    highpoly and <Asset>_XX_NN.blend lowpoly), !Unreal/FBX, !Unreal/GLB, !ZBrush/ZTL.
//    !Renders and !SourceFiles are skipped, !ZBrush/Mesh is the temporary ZTL export folder.
//    From !Unreal/FinalProject the ZIPs of the newest <Asset>_Unreal_<date_time> (UE project) and
//    <Asset>_UEFN_<date_time> (UEFN source) exports are copied to the output as they are.
enum class Layout { Classic, MeshFlow };
QString toString(Layout layout);

// One ZIP per category; categories are never mixed inside an archive.
struct Category {
    QString key;            // "FBX" — also the {format} value of the archive name
    QString title;          // "FBX"
    QStringList folderNames;     // accepted folder paths relative to the root, e.g. "FBX" or "!Unreal/FBX" (case-insensitive)
    QStringList signatureSuffixes; // files that make the package meaningful (".fbx")
    QString signatureLabel;        // "FBX" for the warning text
    bool expectsTextures=false;    // warn (not error) when no texture images are found
    bool classic=true;             // used in the classic layout
    bool meshflow=false;           // used in the MeshFlow pack layout
    QStringList includeFiles;      // file name wildcards that are packed (empty = all files)
    QStringList excludeFiles;      // file name wildcards that are never packed by this category
    // Ready-made ZIP from the newest !Unreal/FinalProject/<Asset>_<kind>_<yyyy-MM-dd_HH-mm-ss> folder
    // ("Unreal" or "UEFN"). Such a category is copied to the output, not packed.
    QString latestExport;
    bool copiesZip() const {return !latestExport.isEmpty();}
    // Info files (e.g. MeshInfo_FBX.json) in the category's source folder that are copied to the
    // output folder under their own name after the category's archive is built.
    QStringList infoFiles;
    bool acceptsFile(const QString& fileName) const;
};
const QList<Category>& categories();
QList<Category> categories(Layout layout);
const Category* category(const QString& key);
QStringList categoryKeys();
QStringList categoryKeys(Layout layout);
// MeshFlow pack folders.
QStringList skippedPackFolders();   // !Renders, !SourceFiles
QString meshTempFolder(const QString& projectRoot); // <root>/!ZBrush/Mesh
QStringList textureSuffixes();

struct DetectedPackage {
    QString category;        // Category::key
    QString sourceFolder;    // absolute; empty when not found
    bool found=false;
    bool include=false;
    bool manual=false;       // source folder reassigned by the user
    qint64 fileCount=0;
    qint64 totalBytes=0;
    qint64 excludedCount=0;
    QString status;          // "Ready" | "Not found" | "Empty" | "Missing folder"
    QStringList warnings;
    QJsonObject toJson() const;
    static DetectedPackage fromJson(const QJsonObject& json);
};

struct ScanResult {
    QString projectRoot;
    QString projectName;
    Layout layout=Layout::Classic;
    QList<DetectedPackage> packages;
    QStringList warnings;
    QStringList notes;       // informational: skipped and unused pack folders
    // !ZBrush/Mesh of a MeshFlow pack (temporary ZTL export data), empty when absent.
    QString meshTempFolder;
    qint64 meshTempBytes=0;
    qint64 meshTempFiles=0;
    QJsonObject toJson() const;
    static ScanResult fromJson(const QJsonObject& json);
};

// Settings of one build. Also the JSON arguments of package.build_archives.
struct BuildSettings {
    QString projectRoot;
    // The full package name is <namePrefix>_<packageIndex>_<packageName>, empty parts left out,
    // e.g. "Pack" + "01" + "Desert_Rocks" = "Pack_01_Desert_Rocks". It is {project_name}.
    QString namePrefix;               // {name_prefix}, e.g. "Pack"
    QString packageIndex;             // {package_index}, e.g. "01"
    QString packageName;              // {name}, e.g. "Desert_Rocks"
    QString outputDirectory;
    QString nameTemplate=QStringLiteral("{project_name}_{format}.zip");
    int compressionLevel=6;           // 0 = store, 1..9 deflate
    bool preserveFolderStructure=true; // keep the category folder as the archive's root folder
    bool overwriteExisting=false;
    bool excludeTemporaryFiles=true;
    QStringList exclusions;
    qint64 largeArchiveBytes=qint64(4)*1024*1024*1024; // warning threshold
    // MeshFlow pack: move !ZBrush/Mesh to the Recycle Bin after a build without failures,
    // when !ZBrush/ZTL holds .ztl files.
    bool clearMeshTemp=false;
    QJsonObject toJson() const;
    static BuildSettings fromJson(const QJsonObject& json);
};

// "01_Desert_Rocks" -> {"01","Desert_Rocks"}; a folder without a leading number keeps its name.
struct FolderNameParts {QString index;QString name;};
FolderNameParts splitFolderName(const QString& folderName);
// Prefix, index and name joined with "_" (empty parts skipped); "Package" when all are empty.
QString fullPackageName(const BuildSettings& settings);
QString archiveName(const BuildSettings& settings,const QString& categoryKey);
// "_5_8" for Pack_X_Project_5_8.zip (the engine the UE project was saved in); empty without one.
QString engineVersionSuffix(const QString& fileName);
// Adds that suffix before ".zip": Desert_Rocks_UE_Project.zip -> Desert_Rocks_UE_Project_5_8.zip.
QString withEngineVersion(const QString& archiveName,const QString& suffix);
// The Output archive name of a package: archiveName(), plus the engine version of a copied UE project ZIP.
QString archiveNameFor(const BuildSettings& settings,const QString& categoryKey,const QString& sourceFolder);
// Output name of a category info file: "MeshInfo_FBX.json" -> "Pack_01_Desert_Rocks_MeshInfo_FBX.json".
QString infoFileName(const BuildSettings& settings,const QString& sourceName);
QString formatBytes(qint64 bytes);
}
