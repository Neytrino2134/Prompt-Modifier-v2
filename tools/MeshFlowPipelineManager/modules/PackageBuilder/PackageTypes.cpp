#include "PackageTypes.h"
#include <QDate>
#include <QDir>
#include <QJsonArray>
#include <QRegularExpression>

namespace MeshFlow::Package {
QString toString(Layout layout) {return layout==Layout::MeshFlow?QStringLiteral("meshflow"):QStringLiteral("classic");}
bool Category::acceptsFile(const QString& fileName) const {
    const auto matches=[&fileName](const QStringList& patterns) {
        for(const auto& pattern:patterns)
            if(QRegularExpression(QRegularExpression::wildcardToRegularExpression(pattern),QRegularExpression::CaseInsensitiveOption).match(fileName).hasMatch())return true;
        return false;
    };
    return (includeFiles.isEmpty() || matches(includeFiles)) && !matches(excludeFiles);
}
const QList<Category>& categories() {
    // Order: classic layout order is Blender, ZBrush, FBX, GLB, Unreal, Previews; the MeshFlow
    // pack order is Blend Lowpoly, Blend Highpoly, Blend Resculpting, ZBrush, FBX, GLB.
    static const QList<Category> values=[] {
        QList<Category> list;
        auto add=[&list](Category c,bool classic,bool meshflow,QStringList include={},QStringList exclude={}) {
            c.classic=classic;c.meshflow=meshflow;c.includeFiles=include;c.excludeFiles=exclude;list<<c;
        };
        add({"Blender","Blender",{"Blender","Blend"},{".blend"},".blend",false},true,false);
        const auto withInfo=[](Category c,const QString& info){c.infoFiles<<info;return c;};
        // !Blend holds three kinds: <Asset>_XX_NN.blend (final lowpoly with LODs), Generated.N.blend
        // (the generated source mesh with textures) and Resculpting.N.blend (a quad mesh with a
        // highpoly Multires modifier for sculpting, without textures).
        add(withInfo({"Blend_Lowpoly","Blend Lowpoly (final)",{"!Blend"},{".blend"},".blend",false},"MeshInfo_BlendFinal.json"),false,true,
            {"*.blend"},{"Generated.*.blend","Resculpting.*.blend"});
        add(withInfo({"Blend_Highpoly","Blend Highpoly (Generated)",{"!Blend"},{".blend"},".blend",false},"MeshInfo_BlendGenerated.json"),false,true,{"Generated.*.blend"});
        add(withInfo({"Blend_Resculpt","Blend Resculpting (Multires)",{"!Blend"},{".blend"},".blend",false},"MeshInfo_BlendResculpting.json"),false,true,{"Resculpting.*.blend"});
        add(withInfo({"ZBrush","ZBrush",{"!ZBrush/ZTL","ZBrush","ZTL"},{".ztl",".zpr"},".ztl",false},"MeshInfo_ZTL.json"),true,true);
        add(withInfo({"FBX","FBX",{"!Unreal/FBX","FBX"},{".fbx"},"FBX",true},"MeshInfo_FBX.json"),true,true);
        add(withInfo({"GLB","GLB",{"!Unreal/GLB","GLB","GLTF","glTF"},{".glb",".gltf"},"GLB/glTF",false},"MeshInfo_GLB.json"),true,true);
        // MeshFlow pack: glTF (.gltf, embedded buffers) is its own archive from !Unreal/GLTF with MeshInfo_GLTF.json.
        // The classic layout keeps a GLTF folder in the GLB category.
        add(withInfo({"GLTF","glTF",{"!Unreal/GLTF"},{".gltf"},"glTF",false},"MeshInfo_GLTF.json"),false,true);
        // !Unreal/FinalProject: the newest Unreal and UEFN exports already hold their ZIPs; they are copied.
        // The plugin names project ZIPs by engine: *_Project_5_8.zip (UE 5.8), *_Project_5_9.zip; older exports *_Project.zip.
        Category project{"UE_Project","UE Project (latest)",{"!Unreal/FinalProject"},{".zip"},"*_Project_5_x.zip",false};
        project.latestExport=QStringLiteral("Unreal");
        project.infoFiles<<QStringLiteral("ProjectInfoUE.json");
        add(project,false,true,{"*_Project.zip","*_Project_[0-9]*_[0-9]*.zip"});
        Category uefn{"UEFN_Source","UEFN Source (latest)",{"!Unreal/FinalProject"},{".zip"},"*_UEFN_Source.zip",false};
        uefn.latestExport=QStringLiteral("UEFN");
        uefn.infoFiles<<QStringLiteral("ProjectInfoUEFN.json");
        add(uefn,false,true,{"*_UEFN_Source.zip"});
        add({"Unreal","Unreal",{"Unreal","UE","UE5","UnrealEngine"},{".uproject"},".uproject",false},true,false);
        add({"Previews","Previews",{"Previews","Preview","Renders","Screenshots"},{".png",".jpg",".jpeg",".webp",".tif",".tiff",".exr",".mp4"},"preview image",false},true,false);
        return list;
    }();
    return values;
}
QList<Category> categories(Layout layout) {
    QList<Category> list;
    for(const auto& c:categories())if(layout==Layout::MeshFlow?c.meshflow:c.classic)list<<c;
    return list;
}
const Category* category(const QString& key) {
    for(const auto& c:categories())if(c.key.compare(key,Qt::CaseInsensitive)==0)return &c;
    return nullptr;
}
QStringList categoryKeys() {QStringList keys;for(const auto& c:categories())keys<<c.key;return keys;}
QStringList categoryKeys(Layout layout) {QStringList keys;for(const auto& c:categories(layout))keys<<c.key;return keys;}
QStringList skippedPackFolders() {return {"!Renders","!SourceFiles"};}
QString meshTempFolder(const QString& projectRoot) {return QDir::cleanPath(QDir(projectRoot).filePath(QStringLiteral("!ZBrush/Mesh")));}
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
    QJsonObject json{{"project_root",projectRoot},{"project_name",projectName},{"layout",toString(layout)},{"packages",list},
                     {"warnings",QJsonArray::fromStringList(warnings)},{"notes",QJsonArray::fromStringList(notes)}};
    if(!meshTempFolder.isEmpty())
        json.insert("mesh_temp",QJsonObject{{"folder",meshTempFolder},{"bytes",double(meshTempBytes)},{"files",double(meshTempFiles)}});
    return json;
}
ScanResult ScanResult::fromJson(const QJsonObject& json) {
    ScanResult r;
    r.projectRoot=json.value("project_root").toString();
    r.projectName=json.value("project_name").toString();
    for(const auto& p:json.value("packages").toArray())r.packages<<DetectedPackage::fromJson(p.toObject());
    for(const auto& w:json.value("warnings").toArray())r.warnings<<w.toString();
    for(const auto& n:json.value("notes").toArray())r.notes<<n.toString();
    r.layout=json.value("layout").toString()==QLatin1String("meshflow")?Layout::MeshFlow:Layout::Classic;
    const auto temp=json.value("mesh_temp").toObject();
    r.meshTempFolder=temp.value("folder").toString();
    r.meshTempBytes=qint64(temp.value("bytes").toDouble());
    r.meshTempFiles=qint64(temp.value("files").toDouble());
    return r;
}

QJsonObject BuildSettings::toJson() const {
    return {{"project_root",projectRoot},{"name_prefix",namePrefix},{"package_index",packageIndex},{"package_name",packageName},{"output_dir",outputDirectory},{"name_template",nameTemplate},
            {"compression_level",compressionLevel},{"preserve_structure",preserveFolderStructure},{"overwrite_existing",overwriteExisting},
            {"exclude_temporary",excludeTemporaryFiles},{"exclusions",QJsonArray::fromStringList(exclusions)},
            {"large_archive_bytes",double(largeArchiveBytes)},{"clear_mesh_temp",clearMeshTemp}};
}
BuildSettings BuildSettings::fromJson(const QJsonObject& json) {
    BuildSettings s;
    s.projectRoot=json.value("project_root").toString();
    s.namePrefix=json.value("name_prefix").toString();
    s.packageIndex=json.value("package_index").toString();
    s.packageName=json.value("package_name").toString();
    s.outputDirectory=json.value("output_dir").toString();
    s.nameTemplate=json.value("name_template").toString(s.nameTemplate);
    s.compressionLevel=qBound(0,json.value("compression_level").toInt(s.compressionLevel),9);
    s.preserveFolderStructure=json.value("preserve_structure").toBool(s.preserveFolderStructure);
    s.overwriteExisting=json.value("overwrite_existing").toBool(false);
    s.excludeTemporaryFiles=json.value("exclude_temporary").toBool(true);
    if(json.contains("exclusions")) {for(const auto& e:json.value("exclusions").toArray())s.exclusions<<e.toString();}
    if(json.contains("large_archive_bytes"))s.largeArchiveBytes=qint64(json.value("large_archive_bytes").toDouble());
    s.clearMeshTemp=json.value("clear_mesh_temp").toBool(false);
    return s;
}

FolderNameParts splitFolderName(const QString& folderName) {
    static const QRegularExpression numbered(QStringLiteral(R"(^\s*(\d{1,4})[\s_.\-]+(\S.*?)\s*$)"));
    const auto match=numbered.match(folderName);
    if(match.hasMatch())return {match.captured(1),match.captured(2)};
    return {QString(),folderName.trimmed()};
}
QString fullPackageName(const BuildSettings& settings) {
    QStringList parts;
    for(const QString& part:{settings.namePrefix,settings.packageIndex,settings.packageName}) {
        QString clean=part.trimmed();
        while(clean.startsWith('_'))clean.remove(0,1);
        while(clean.endsWith('_'))clean.chop(1);
        if(!clean.isEmpty())parts<<clean;
    }
    return parts.isEmpty()?QStringLiteral("Package"):parts.join('_');
}
QString archiveName(const BuildSettings& settings,const QString& categoryKey) {
    QString name=settings.nameTemplate.trimmed().isEmpty()?QStringLiteral("{project_name}_{format}.zip"):settings.nameTemplate.trimmed();
    const QString project=fullPackageName(settings);
    name.replace("{project_name}",project).replace("{package_name}",project)
        .replace("{name_prefix}",settings.namePrefix.trimmed()).replace("{package_index}",settings.packageIndex.trimmed())
        .replace("{name}",settings.packageName.trimmed()).replace("{format}",categoryKey)
        .replace("{date}",QDate::currentDate().toString("yyyy-MM-dd"));
    // An archive name is a single file name: no folders, no characters Windows rejects.
    name.replace(QRegularExpression(QStringLiteral(R"([<>:"/\\|?*\x00-\x1f])")),QStringLiteral("_"));
    name=name.trimmed();
    while(name.endsWith('.'))name.chop(1);
    if(!name.endsWith(QLatin1String(".zip"),Qt::CaseInsensitive))name+=QLatin1String(".zip");
    return name;
}
QString engineVersionSuffix(const QString& fileName) {
    static const QRegularExpression versioned(QStringLiteral(R"(_Project(_\d+_\d+)\.zip$)"),QRegularExpression::CaseInsensitiveOption);
    const auto match=versioned.match(fileName);
    return match.hasMatch()?match.captured(1):QString();
}
QString withEngineVersion(const QString& archiveName,const QString& suffix) {
    if(suffix.isEmpty() || !archiveName.endsWith(QLatin1String(".zip"),Qt::CaseInsensitive))return archiveName;
    const QString stem=archiveName.chopped(4);
    return stem.endsWith(suffix,Qt::CaseInsensitive)?archiveName:stem+suffix+QStringLiteral(".zip");
}
QString archiveNameFor(const BuildSettings& settings,const QString& categoryKey,const QString& sourceFolder) {
    const auto* info=category(categoryKey);
    QString name=archiveName(settings,info?info->key:categoryKey);
    if(info && info->copiesZip() && !sourceFolder.isEmpty())
        for(const auto& file:QDir(sourceFolder).entryInfoList(QDir::Files,QDir::Name))
            if(info->acceptsFile(file.fileName())) return withEngineVersion(name,engineVersionSuffix(file.fileName()));
    return name;
}
QString infoFileName(const BuildSettings& settings,const QString& sourceName) {
    QString name=fullPackageName(settings)+'_'+sourceName;
    name.replace(QRegularExpression(QStringLiteral(R"([<>:"/\\|?*\x00-\x1f])")),QStringLiteral("_"));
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
