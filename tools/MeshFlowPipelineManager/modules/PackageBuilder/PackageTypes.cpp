#include "PackageTypes.h"
#include <QDate>
#include <QJsonArray>
#include <QRegularExpression>

namespace MeshFlow::Package {
const QList<Category>& categories() {
    static const QList<Category> values={
        {"Blender","Blender",{"Blender","Blend"},{".blend"},".blend",false},
        {"ZBrush","ZBrush",{"ZBrush","ZTL"},{".ztl",".zpr"},".ztl",false},
        {"FBX","FBX",{"FBX"},{".fbx"},"FBX",true},
        {"GLB","GLB",{"GLB","GLTF","glTF"},{".glb",".gltf"},"GLB/glTF",false},
        {"Unreal","Unreal",{"Unreal","UE","UE5","UnrealEngine"},{".uproject"},".uproject",false},
        {"Previews","Previews",{"Previews","Preview","Renders","Screenshots"},{".png",".jpg",".jpeg",".webp",".tif",".tiff",".exr",".mp4"},"preview image",false},
    };
    return values;
}
const Category* category(const QString& key) {
    for(const auto& c:categories())if(c.key.compare(key,Qt::CaseInsensitive)==0)return &c;
    return nullptr;
}
QStringList categoryKeys() {QStringList keys;for(const auto& c:categories())keys<<c.key;return keys;}
QStringList textureSuffixes() {return {".png",".jpg",".jpeg",".tga",".tif",".tiff",".exr",".bmp",".dds",".psd",".hdr",".webp"};}

QJsonObject DetectedPackage::toJson() const {
    return {{"category",category},{"source_folder",sourceFolder},{"found",found},{"include",include},{"manual",manual},
            {"file_count",double(fileCount)},{"total_bytes",double(totalBytes)},{"excluded_count",double(excludedCount)},
            {"status",status},{"warnings",QJsonArray::fromStringList(warnings)}};
}
DetectedPackage DetectedPackage::fromJson(const QJsonObject& json) {
    DetectedPackage p;
    p.category=json.value("category").toString();
    p.sourceFolder=json.value("source_folder").toString();
    p.found=json.value("found").toBool();
    p.include=json.value("include").toBool();
    p.manual=json.value("manual").toBool();
    p.fileCount=qint64(json.value("file_count").toDouble());
    p.totalBytes=qint64(json.value("total_bytes").toDouble());
    p.excludedCount=qint64(json.value("excluded_count").toDouble());
    p.status=json.value("status").toString();
    for(const auto& w:json.value("warnings").toArray())p.warnings<<w.toString();
    return p;
}
QJsonObject ScanResult::toJson() const {
    QJsonArray list;
    for(const auto& p:packages)list.append(p.toJson());
    return {{"project_root",projectRoot},{"project_name",projectName},{"packages",list},{"warnings",QJsonArray::fromStringList(warnings)}};
}
ScanResult ScanResult::fromJson(const QJsonObject& json) {
    ScanResult r;
    r.projectRoot=json.value("project_root").toString();
    r.projectName=json.value("project_name").toString();
    for(const auto& p:json.value("packages").toArray())r.packages<<DetectedPackage::fromJson(p.toObject());
    for(const auto& w:json.value("warnings").toArray())r.warnings<<w.toString();
    return r;
}

QJsonObject BuildSettings::toJson() const {
    return {{"project_root",projectRoot},{"package_name",packageName},{"output_dir",outputDirectory},{"name_template",nameTemplate},
            {"compression_level",compressionLevel},{"preserve_structure",preserveFolderStructure},{"overwrite_existing",overwriteExisting},
            {"exclude_temporary",excludeTemporaryFiles},{"exclusions",QJsonArray::fromStringList(exclusions)},
            {"large_archive_bytes",double(largeArchiveBytes)}};
}
BuildSettings BuildSettings::fromJson(const QJsonObject& json) {
    BuildSettings s;
    s.projectRoot=json.value("project_root").toString();
    s.packageName=json.value("package_name").toString();
    s.outputDirectory=json.value("output_dir").toString();
    s.nameTemplate=json.value("name_template").toString(s.nameTemplate);
    s.compressionLevel=qBound(0,json.value("compression_level").toInt(s.compressionLevel),9);
    s.preserveFolderStructure=json.value("preserve_structure").toBool(s.preserveFolderStructure);
    s.overwriteExisting=json.value("overwrite_existing").toBool(false);
    s.excludeTemporaryFiles=json.value("exclude_temporary").toBool(true);
    if(json.contains("exclusions")) {for(const auto& e:json.value("exclusions").toArray())s.exclusions<<e.toString();}
    if(json.contains("large_archive_bytes"))s.largeArchiveBytes=qint64(json.value("large_archive_bytes").toDouble());
    return s;
}

QString archiveName(const BuildSettings& settings,const QString& categoryKey) {
    QString name=settings.nameTemplate.trimmed().isEmpty()?QStringLiteral("{project_name}_{format}.zip"):settings.nameTemplate.trimmed();
    const QString project=settings.packageName.trimmed().isEmpty()?QStringLiteral("Package"):settings.packageName.trimmed();
    name.replace("{project_name}",project).replace("{package_name}",project).replace("{format}",categoryKey)
        .replace("{date}",QDate::currentDate().toString("yyyy-MM-dd"));
    // An archive name is a single file name: no folders, no characters Windows rejects.
    name.replace(QRegularExpression(QStringLiteral(R"([<>:"/\\|?*\x00-\x1f])")),QStringLiteral("_"));
    name=name.trimmed();
    while(name.endsWith('.'))name.chop(1);
    if(!name.endsWith(QLatin1String(".zip"),Qt::CaseInsensitive))name+=QLatin1String(".zip");
    return name;
}
QString formatBytes(qint64 bytes) {
    const double b=double(bytes);
    if(b<1024)return QStringLiteral("%1 B").arg(bytes);
    if(b<1024.0*1024)return QStringLiteral("%1 KB").arg(b/1024,0,'f',1);
    if(b<1024.0*1024*1024)return QStringLiteral("%1 MB").arg(b/1024/1024,0,'f',1);
    return QStringLiteral("%1 GB").arg(b/1024/1024/1024,0,'f',2);
}
}
