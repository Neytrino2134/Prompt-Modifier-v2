#pragma once
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace MeshFlow::Package {

// One ZIP per category; categories are never mixed inside an archive.
struct Category {
    QString key;            // "FBX" — also the {format} value of the archive name
    QString title;          // "FBX"
    QStringList folderNames;     // accepted root folder names (case-insensitive)
    QStringList signatureSuffixes; // files that make the package meaningful (".fbx")
    QString signatureLabel;        // "FBX" for the warning text
    bool expectsTextures=false;    // warn (not error) when no texture images are found
};
const QList<Category>& categories();
const Category* category(const QString& key);
QStringList categoryKeys();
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
    QList<DetectedPackage> packages;
    QStringList warnings;
    QJsonObject toJson() const;
    static ScanResult fromJson(const QJsonObject& json);
};

// Settings of one build. Also the JSON arguments of package.build_archives.
struct BuildSettings {
    QString projectRoot;
    QString packageName;              // {project_name}
    QString outputDirectory;
    QString nameTemplate=QStringLiteral("{project_name}_{format}.zip");
    int compressionLevel=6;           // 0 = store, 1..9 deflate
    bool preserveFolderStructure=true; // keep the category folder as the archive's root folder
    bool overwriteExisting=false;
    bool excludeTemporaryFiles=true;
    QStringList exclusions;
    qint64 largeArchiveBytes=qint64(4)*1024*1024*1024; // warning threshold
    QJsonObject toJson() const;
    static BuildSettings fromJson(const QJsonObject& json);
};

QString archiveName(const BuildSettings& settings,const QString& categoryKey);
QString formatBytes(qint64 bytes);
}
