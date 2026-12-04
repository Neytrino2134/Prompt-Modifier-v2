#include "MediaGallery.h"
#include "core/LongPath.h"
#include "core/ToolRegistry.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/PackageBuilder/ExclusionRules.h"
#include "modules/PackageBuilder/PackageScanner.h"
#include "modules/PackageBuilder/PackageTypes.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <filesystem>

namespace MeshFlow::Media {
namespace {
const QString kBranding=QStringLiteral("D:/Work/3D Stocks/MeshFlow Store/Branding/FAB Media Gallery");
QString clean(const QString& path) {return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
// Child folder by name, case-insensitive, never through a link.
QString childFolder(const QString& parent,const QString& name) {
    if(parent.isEmpty())return {};
    for(const auto& folder:QDir(parent).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDir::Name))
        if(!folder.isSymLink() && !folder.isJunction() && folder.fileName().compare(name,Qt::CaseInsensitive)==0)return clean(folder.absoluteFilePath());
    return {};
}
QString rendersFolderOf(const QString& exportFolder) {
    for(const auto& folder:QDir(exportFolder).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDir::Name))
        if(!folder.isSymLink() && !folder.isJunction() && folder.fileName().endsWith(QLatin1String("_Renders"),Qt::CaseInsensitive)
           && !QDir(folder.absoluteFilePath()).isEmpty(QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot))
            return clean(folder.absoluteFilePath());
    return {};
}
bool replaceFile(const QString& from,const QString& to,QString* error) {
    std::error_code ec;
    std::filesystem::rename(fsPath(from),fsPath(to),ec);  // replaces an existing file
    if(ec) {*error=QString::fromLocal8Bit(ec.message().c_str());return false;}
    return true;
}
}

GalleryConfig GalleryConfig::defaults() {
    GalleryConfig c;
    c.photoshopPath=QStringLiteral("C:/Program Files/Adobe/Adobe Photoshop 2024/Photoshop.exe");
    c.galleryTemplate=kBranding+QStringLiteral("/FAB_Media_Gallery.psd");
    c.assetsTemplate=kBranding+QStringLiteral("/TempAssets/TemplateAllAssets.psd");
    c.rendersDir=kBranding+QStringLiteral("/TempAssets/!Renders");
    c.unrealRendersDir=kBranding+QStringLiteral("/TempAssets/!UnrealRenders");
    c.resultsDir=kBranding+QStringLiteral("/FAB_Media_Gallery-assets");
    return c;
}
GalleryConfig GalleryConfig::load() {
    const auto d=defaults();
    QSettings s;
    s.beginGroup(QStringLiteral("media_gallery"));
    const auto value=[&s](const char* key,const QString& fallback){
        const QString v=s.value(QLatin1String(key)).toString().trimmed();
        return v.isEmpty()?fallback:QDir::fromNativeSeparators(v);
    };
    GalleryConfig c;
    c.photoshopPath=value("photoshop",d.photoshopPath);
    c.galleryTemplate=value("gallery_template",d.galleryTemplate);
    c.assetsTemplate=value("assets_template",d.assetsTemplate);
    c.rendersDir=value("renders_dir",d.rendersDir);
    c.unrealRendersDir=value("unreal_renders_dir",d.unrealRendersDir);
    c.resultsDir=value("results_dir",d.resultsDir);
    return c;
}
void GalleryConfig::save() const {
    const auto d=defaults();
    QSettings s;
    s.beginGroup(QStringLiteral("media_gallery"));
    // A value equal to the default is stored empty, so the defaults can change later.
    const auto store=[&s](const char* key,const QString& value,const QString& fallback){
        s.setValue(QLatin1String(key),QDir::cleanPath(value)==QDir::cleanPath(fallback)?QString():value);
    };
    store("photoshop",photoshopPath,d.photoshopPath);
    store("gallery_template",galleryTemplate,d.galleryTemplate);
    store("assets_template",assetsTemplate,d.assetsTemplate);
    store("renders_dir",rendersDir,d.rendersDir);
    store("unreal_renders_dir",unrealRendersDir,d.unrealRendersDir);
    store("results_dir",resultsDir,d.resultsDir);
}
QStringList GalleryConfig::problems() const {
    QStringList list;
    if(!QFileInfo(photoshopPath).isFile())list<<QStringLiteral("Photoshop not found: %1").arg(QDir::toNativeSeparators(photoshopPath));
    if(!QFileInfo(galleryTemplate).isFile())list<<QStringLiteral("Gallery template not found: %1").arg(QDir::toNativeSeparators(galleryTemplate));
    if(!QFileInfo(assetsTemplate).isFile())list<<QStringLiteral("Assets template not found: %1").arg(QDir::toNativeSeparators(assetsTemplate));
    return list;
}
QJsonObject GalleryConfig::toJson() const {
    return {{"photoshop",QDir::toNativeSeparators(photoshopPath)},{"gallery_template",QDir::toNativeSeparators(galleryTemplate)},
            {"assets_template",QDir::toNativeSeparators(assetsTemplate)},{"renders_dir",QDir::toNativeSeparators(rendersDir)},
            {"unreal_renders_dir",QDir::toNativeSeparators(unrealRendersDir)},{"results_dir",QDir::toNativeSeparators(resultsDir)}};
}

QJsonObject PackSources::toJson() const {
    const auto stats=[](const QString& folder){
        const auto s=folderStats(folder);
        return QJsonObject{{"folder",QDir::toNativeSeparators(folder)},{"files",double(s.files)},{"bytes",double(s.bytes)}};
    };
    return {{"pack_root",QDir::toNativeSeparators(packRoot)},{"renders",stats(renders)},
            {"unreal_export",QDir::toNativeSeparators(unrealExport)},{"unreal_renders",stats(unrealRenders)},
            {"gallery_folder",stats(galleryFolder)},{"notes",QJsonArray::fromStringList(notes)}};
}
QString packGalleryFolder(const QString& packRoot) {return packRoot.isEmpty()?QString():QDir::cleanPath(clean(packRoot)+QStringLiteral("/MediaGallery/FAB"));}
PackSources findSources(const QString& packRoot) {
    PackSources s;
    s.packRoot=clean(packRoot);
    if(s.packRoot.isEmpty() || !QFileInfo(s.packRoot).isDir()) {s.notes<<QStringLiteral("Pack folder not found.");return s;}
    s.galleryFolder=packGalleryFolder(s.packRoot);
    s.renders=childFolder(s.packRoot,QStringLiteral("!Renders"));
    if(s.renders.isEmpty())s.notes<<QStringLiteral("The pack has no !Renders folder.");
    const QString finalProject=childFolder(childFolder(s.packRoot,QStringLiteral("!Unreal")),QStringLiteral("FinalProject"));
    static const QRegularExpression stamped(QStringLiteral(R"(^.+_Unreal_(\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2})$)"),QRegularExpression::CaseInsensitiveOption);
    QString bestStamp;
    if(!finalProject.isEmpty()) {
        for(const auto& folder:QDir(finalProject).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDir::Name)) {
            const auto match=stamped.match(folder.fileName());
            if(folder.isSymLink() || folder.isJunction() || !match.hasMatch() || match.captured(1)<=bestStamp)continue;
            const QString renders=rendersFolderOf(folder.absoluteFilePath());
            if(renders.isEmpty())continue;  // an export without renders (e.g. still running)
            s.unrealExport=clean(folder.absoluteFilePath());
            s.unrealRenders=renders;
            bestStamp=match.captured(1);
        }
    }
    if(s.unrealRenders.isEmpty())s.notes<<QStringLiteral("No !Unreal/FinalProject/<Asset>_Unreal_<date_time> export with a *_Renders folder.");
    else s.notes<<QStringLiteral("Unreal renders from the newest export %1.").arg(QFileInfo(s.unrealExport).fileName());
    return s;
}
FolderStats folderStats(const QString& folder) {
    FolderStats stats;
    if(folder.isEmpty() || !QFileInfo(folder).isDir())return stats;
    QDirIterator it(folder,QDir::Files|QDir::Hidden|QDir::System|QDir::NoSymLinks,QDirIterator::Subdirectories);
    while(it.hasNext()) {it.next();++stats.files;stats.bytes+=it.fileInfo().size();}
    return stats;
}

QJsonObject CopyResult::toJson() const {
    return {{"copied",double(copied)},{"bytes",double(bytes)},{"removed",double(removed)},
            {"errors",QJsonArray::fromStringList(errors)},{"cancelled",cancelled}};
}
QString checkCopyPair(const QString& source,const QString& target) {
    const QString s=clean(source),t=clean(target);
    if(s.isEmpty() || !QFileInfo(s).isDir())return QStringLiteral("Source folder not found: %1").arg(QDir::toNativeSeparators(source));
    if(t.isEmpty())return QStringLiteral("No target folder is set.");
    if(QDir(t).isRoot() || QFileInfo(t).isRoot())return QStringLiteral("A drive root cannot be the target: %1").arg(QDir::toNativeSeparators(t));
    if(Package::PackageScanner::isInside(t,s) || Package::PackageScanner::isInside(s,t))
        return QStringLiteral("Source and target overlap: %1 / %2").arg(QDir::toNativeSeparators(s),QDir::toNativeSeparators(t));
    return {};
}
QString packMeshInfo(const QString& packRoot) {
    const QString root=clean(packRoot);
    if(root.isEmpty())return {};
    const QString exported=root+QStringLiteral("/!Unreal/FBX/")+kMeshInfoName;
    if(QFileInfo(exported).isFile())return exported;
    const auto output=QDir(root+QStringLiteral("/Output")).entryInfoList({QStringLiteral("*")+kMeshInfoName},QDir::Files,QDir::Time);
    return output.isEmpty()?QString():output.first().absoluteFilePath();
}

QJsonObject meshInfoSummary(const QString& file) {
    QJsonObject summary{{"file",QDir::toNativeSeparators(file)},{"exists",QFileInfo(file).isFile()}};
    if(!QFileInfo(file).isFile())return summary;
    QFile in(file);
    if(!in.open(QIODevice::ReadOnly))return summary;
    const auto json=QJsonDocument::fromJson(in.readAll()).object();
    const auto geometry=json.value("fab_technical_details").toObject().value("geometry").toObject();
    const int lods=json.contains("lod_count")?json.value("lod_count").toInt():geometry.value("lods").toInt();
    QJsonArray budgets;
    const auto roles=geometry.value("statistics_by_role").toObject();
    for(int i=0;i<lods;++i) {
        const auto role=roles.value(QStringLiteral("LOD%1").arg(i)).toObject();
        if(!role.isEmpty())budgets.append(qRound(role.value("triangles").toObject().value("average").toDouble()));
    }
    const QString index=json.value("NameIndex").toString(),name=json.value("AssetName").toString();
    summary.insert("pack",index.isEmpty()?name:index+QLatin1Char('_')+name);
    summary.insert("preset",json.value("meshflow_lod_preset").toString());
    summary.insert("lod_count",lods);
    if(lods>0)summary.insert("lod_wording",QStringLiteral("%1 LODs (LOD0–LOD%2)").arg(lods).arg(lods-1));
    summary.insert("lod_triangles_per_asset",budgets);
    summary.insert("assets",geometry.value("assets"));
    summary.insert("schema_version",json.value("schema_version"));
    summary.insert("modified",QFileInfo(file).lastModified().toString(Qt::ISODate));
    summary.insert("size",double(QFileInfo(file).size()));
    return summary;
}

CopyResult copyFolder(const QString& source,const QString& target,bool removeStale,const std::atomic_bool* cancel,
                      const std::function<void(qint64,const QString&)>& onBytes,const QStringList& skipNames) {
    const auto skipped=[&](const QFileInfo& info){return skipNames.contains(info.fileName(),Qt::CaseInsensitive);};
    CopyResult result;
    if(const auto problem=checkCopyPair(source,target);!problem.isEmpty()) {result.errors<<problem;return result;}
    const QString from=clean(source),to=clean(target);
    if(!QDir().mkpath(to)) {result.errors<<QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(to));return result;}
    QSet<QString> sourceFiles;
    QByteArray buffer(4<<20,Qt::Uninitialized);
    QDirIterator it(from,QDir::Files|QDir::Hidden|QDir::System|QDir::NoSymLinks,QDirIterator::Subdirectories);
    while(it.hasNext()) {
        if(cancel && cancel->load()) {result.cancelled=true;return result;}
        it.next();
        const QFileInfo info=it.fileInfo();
        if(Package::ExclusionRules::isOwnTemporaryFile(info.fileName()) || skipped(info))continue;
        const QString relative=QDir(from).relativeFilePath(info.absoluteFilePath());
        sourceFiles.insert(relative.toLower());
        const QString destination=to+'/'+relative;
        if(!QDir().mkpath(QFileInfo(destination).absolutePath())) {result.errors<<QStringLiteral("Cannot create the folder for %1").arg(relative);continue;}
        const QString partial=destination+'.'+QString::number(QRandomGenerator::global()->generate64(),36)+Package::ExclusionRules::temporarySuffix();
        QString error;
        {
            QFile in(info.absoluteFilePath()),out(partial);
            if(!in.open(QIODevice::ReadOnly))error=in.errorString();
            else if(!out.open(QIODevice::WriteOnly|QIODevice::NewOnly))error=out.errorString();
            else {
                qint64 read=0;
                while((read=in.read(buffer.data(),buffer.size()))>0) {
                    if(cancel && cancel->load()) {result.cancelled=true;break;}
                    if(out.write(buffer.constData(),read)!=read) {error=out.errorString();break;}
                    if(onBytes)onBytes(read,relative);
                }
                if(read<0)error=in.errorString();
                out.close();
                if(error.isEmpty() && !result.cancelled && QFileInfo(partial).size()!=info.size())error=QStringLiteral("copied size differs");
            }
        }
        if(result.cancelled || !error.isEmpty()) {
            QFile::remove(partial);
            if(result.cancelled)return result;
            result.errors<<QStringLiteral("%1: %2").arg(relative,error);
            continue;
        }
        if(!replaceFile(partial,destination,&error)) {
            QFile::remove(partial);
            result.errors<<QStringLiteral("%1: cannot replace the old file (%2)").arg(relative,error);
            continue;
        }
        ++result.copied;
        result.bytes+=info.size();
    }
    if(removeStale && result.errors.isEmpty()) {
        // Only after a complete copy: never leave the target with fewer files on an error.
        QStringList stale;
        QDirIterator old(to,QDir::Files|QDir::Hidden|QDir::System|QDir::NoSymLinks,QDirIterator::Subdirectories);
        while(old.hasNext()) {
            old.next();
            const QString relative=QDir(to).relativeFilePath(old.fileInfo().absoluteFilePath());
            if(!sourceFiles.contains(relative.toLower()) && !skipped(old.fileInfo()))stale<<old.fileInfo().absoluteFilePath();
        }
        for(const auto& file:stale) {
            if(QFile::moveToTrash(file))++result.removed;
            else result.errors<<QStringLiteral("Cannot move %1 to the Recycle Bin").arg(QDir::toNativeSeparators(file));
        }
    }
    return result;
}

namespace {
QJsonObject stringProperty(const QString& description) {return {{"type","string"},{"description",description}};}
QJsonObject boolProperty(const QString& description) {return {{"type","boolean"},{"description",description}};}

ToolResult inspectPack(const QJsonObject& args,ToolContext&) {
    const auto config=GalleryConfig::load();
    const auto sources=findSources(args.value("pack_root").toString());
    QJsonObject data=sources.toJson();
    data.insert("config",config.toJson());
    data.insert("config_problems",QJsonArray::fromStringList(config.problems()));
    const auto stats=[](const QString& folder){
        const auto s=folderStats(folder);
        return QJsonObject{{"folder",QDir::toNativeSeparators(folder)},{"exists",QFileInfo(folder).isDir()},{"files",double(s.files)},{"bytes",double(s.bytes)}};
    };
    data.insert("temp_renders",stats(config.rendersDir));
    data.insert("temp_unreal_renders",stats(config.unrealRendersDir));
    data.insert("results",stats(config.resultsDir));
    // What Photoshop reads (the copy next to the assets) and what the pack has now.
    const auto assets=meshInfoSummary(QDir(config.resultsDir).filePath(kMeshInfoName));
    data.insert("assets_mesh_info",assets);
    if(!sources.packRoot.isEmpty()) {
        const auto pack=meshInfoSummary(packMeshInfo(sources.packRoot));
        data.insert("pack_mesh_info",pack);
        QStringList issues;
        if(!assets.value("exists").toBool())issues<<QStringLiteral("no MeshInfo next to the assets yet (Copy Assets copies it)");
        else if(pack.value("exists").toBool()) {
            if(assets.value("pack").toString()!=pack.value("pack").toString())issues<<QStringLiteral("the copy belongs to %1").arg(assets.value("pack").toString());
            else if(assets.value("lod_count")!=pack.value("lod_count") || assets.value("preset")!=pack.value("preset") ||
                    assets.value("size")!=pack.value("size"))issues<<QStringLiteral("the pack's MeshInfo changed since the copy");
        }
        data.insert("mesh_info_issues",QJsonArray::fromStringList(issues));
    }
    return ToolResult::success(data);
}

// Copies several folder pairs with one progress bar over all bytes.
ToolResult copyPairs(const QList<QPair<QString,QString>>& pairs,const QStringList& labels,bool removeStale,ToolContext& context,
                     const QStringList& skipNames={}) {
    qint64 total=0,done=0,files=0,doneFiles=0;
    for(const auto& [from,to]:pairs) {const auto s=folderStats(from);total+=s.bytes;files+=s.files;}
    QJsonArray results;
    QStringList errors;
    bool cancelled=false;
    for(int i=0;i<pairs.size() && !cancelled;++i) {
        const auto& [from,to]=pairs.at(i);
        context.info(QStringLiteral("%1: %2 -> %3").arg(labels.value(i),QDir::toNativeSeparators(from),QDir::toNativeSeparators(to)));
        QString lastFile;
        const auto result=copyFolder(from,to,removeStale,context.cancelFlag,[&](qint64 bytes,const QString& file){
            done+=bytes;
            if(file!=lastFile) {lastFile=file;++doneFiles;}
            ToolProgress p;
            p.overall=total>0?double(done)/double(total):0;
            p.current=file;p.bytesDone=done;p.bytesTotal=total;p.filesDone=doneFiles;p.filesTotal=files;
            context.progress(p);
        },skipNames);
        cancelled=result.cancelled;
        for(const auto& e:result.errors) {errors<<labels.value(i)+QStringLiteral(": ")+e;context.error(errors.last());}
        if(!cancelled)
            context.info(QStringLiteral("%1: %2 files copied (%3)%4").arg(labels.value(i)).arg(result.copied).arg(Package::formatBytes(result.bytes))
                             .arg(removeStale?QStringLiteral(", %1 old files moved to the Recycle Bin").arg(result.removed):QString()));
        auto json=result.toJson();
        json.insert("label",labels.value(i));
        json.insert("source",QDir::toNativeSeparators(from));
        json.insert("target",QDir::toNativeSeparators(to));
        results.append(json);
    }
    const QJsonObject data{{"copies",results}};
    if(cancelled)return ToolResult::cancel(data);
    if(!errors.isEmpty())return ToolResult::failure(errors.join('\n'),data);
    ToolProgress p;p.overall=1;p.bytesDone=total;p.bytesTotal=total;p.filesDone=files;p.filesTotal=files;
    context.progress(p);
    return ToolResult::success(data);
}

ToolResult copyAssets(const QJsonObject& args,ToolContext& context) {
    const auto config=GalleryConfig::load();
    const auto sources=findSources(args.value("pack_root").toString());
    if(sources.renders.isEmpty() && sources.unrealRenders.isEmpty())
        return ToolResult::failure(QStringLiteral("Nothing to copy: %1").arg(sources.notes.join(' ')),sources.toJson());
    QList<QPair<QString,QString>> pairs;
    QStringList labels;
    for(const auto& note:sources.notes)context.info(note);
    if(!sources.renders.isEmpty()) {pairs<<qMakePair(sources.renders,config.rendersDir);labels<<QStringLiteral("!Renders");}
    else context.warning(QStringLiteral("!Renders skipped: the pack has none."));
    if(!sources.unrealRenders.isEmpty()) {pairs<<qMakePair(sources.unrealRenders,config.unrealRendersDir);labels<<QStringLiteral("!UnrealRenders");}
    else context.warning(QStringLiteral("!UnrealRenders skipped: no Unreal export with renders."));
    for(const auto& [from,to]:pairs)
        if(const auto problem=checkCopyPair(from,to);!problem.isEmpty())return ToolResult::failure(problem);
    auto result=copyPairs(pairs,labels,args.value("remove_stale").toBool(false),context);
    if(!result.ok)return result;
    // The pack's data for the Photoshop templates goes next to the gallery assets.
    QJsonObject copied;
    const auto place=[&](const QString& from,const QString& name)->bool{
        const QString to=QDir(config.resultsDir).filePath(name);
        QString error;
        if(from.isEmpty() || !QFileInfo(from).isFile()) {context.warning(QStringLiteral("%1 not copied: the pack has none.").arg(name));return false;}
        if(!QDir().mkpath(config.resultsDir)) {context.error(QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(config.resultsDir)));return false;}
        const QString partial=to+Package::ExclusionRules::temporarySuffix();
        QFile::remove(partial);
        if(!QFile::copy(from,partial) || !replaceFile(partial,to,&error)) {
            QFile::remove(partial);
            context.error(QStringLiteral("%1 could not be copied to %2 %3").arg(name,QDir::toNativeSeparators(config.resultsDir),error));
            return false;
        }
        context.info(QStringLiteral("%1 -> %2").arg(QDir::toNativeSeparators(from),QDir::toNativeSeparators(to)));
        return true;
    };
    if(place(packMeshInfo(sources.packRoot),kMeshInfoName)) {
        const auto summary=meshInfoSummary(QDir(config.resultsDir).filePath(kMeshInfoName));
        copied.insert("mesh_info",summary);
        context.info(QStringLiteral("MeshInfo for Photoshop: %1, preset %2, %3").arg(summary.value("pack").toString(),
                         summary.value("preset").toString().isEmpty()?QStringLiteral("none (older export)"):summary.value("preset").toString(),
                         summary.value("lod_wording").toString()));
    }
    if(!sources.unrealExport.isEmpty() && place(sources.unrealExport+QStringLiteral("/ProjectInfoUE.json"),kProjectInfoName))
        copied.insert("project_info",QDir::toNativeSeparators(QDir(config.resultsDir).filePath(kProjectInfoName)));
    result.data.insert("pack_data",copied);
    return result;
}

ToolResult openTemplates(const QJsonObject&,ToolContext& context) {
    const auto config=GalleryConfig::load();
    if(const auto problems=config.problems();!problems.isEmpty())return ToolResult::failure(problems.join('\n'));
    const QStringList files{QDir::toNativeSeparators(config.galleryTemplate),QDir::toNativeSeparators(config.assetsTemplate)};
    qint64 pid=0;
    if(!QProcess::startDetached(QDir::toNativeSeparators(config.photoshopPath),files,QFileInfo(config.galleryTemplate).absolutePath(),&pid))
        return ToolResult::failure(QStringLiteral("Photoshop could not be started: %1").arg(QDir::toNativeSeparators(config.photoshopPath)));
    context.info(QStringLiteral("Photoshop opens %1 and %2").arg(QFileInfo(config.galleryTemplate).fileName(),QFileInfo(config.assetsTemplate).fileName()));
    return ToolResult::success({{"pid",double(pid)},{"files",QJsonArray::fromStringList(files)}});
}

ToolResult collectResults(const QJsonObject& args,ToolContext& context) {
    const auto config=GalleryConfig::load();
    const QString pack=clean(args.value("pack_root").toString());
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(args.value("pack_root").toString()));
    if(folderStats(config.resultsDir).files==0)
        return ToolResult::failure(QStringLiteral("No gallery results in %1 yet. Export the gallery from Photoshop first.").arg(QDir::toNativeSeparators(config.resultsDir)));
    const QString target=packGalleryFolder(pack);
    if(const auto problem=checkCopyPair(config.resultsDir,target);!problem.isEmpty())return ToolResult::failure(problem);
    if(const auto gallery=Market::fabGallery(pack);gallery.motion)
        context.warning(QStringLiteral("This pack has a MeshFlow Motion gallery (%1): Fab gets that one, not these Photoshop results.")
                            .arg(QDir::toNativeSeparators(gallery.path)));
    // The pack data copied for Photoshop stays out of the pack's gallery (Fab uploads only its images).
    auto result=copyPairs({qMakePair(config.resultsDir,target)},{QStringLiteral("MediaGallery/FAB")},args.value("remove_stale").toBool(false),context,
                          {kMeshInfoName,kProjectInfoName});
    result.data.insert("gallery_folder",QDir::toNativeSeparators(target));
    return result;
}
}

void registerTools(ToolRegistry& registry) {
    const QJsonObject packProperty{{"pack_root",stringProperty("Finished asset pack, e.g. D:/Work/3D Stocks/3D Asset Packs/!FinalAssetPacks/01_Desert_Rocks")}};
    ToolDescriptor inspect;
    inspect.id="media.inspect_pack";
    inspect.module="media_gallery";
    inspect.title="Inspect Pack for the Media Gallery";
    inspect.description="Finds the pack's !Renders and the newest Unreal export renders, and reports the Photoshop environment (templates, TempAssets folders, results folder). Read-only.";
    inspect.inputSchema={{"type","object"},{"properties",packProperty},{"required",QJsonArray{"pack_root"}}};
    inspect.pathArguments={"pack_root"};
    registry.registerTool(inspect,inspectPack);

    auto copyProperties=packProperty;
    copyProperties.insert("remove_stale",boolProperty("Also move files the source does not have to the Recycle Bin (default false: only add and replace)"));
    ToolDescriptor copy;
    copy.id="media.copy_assets";
    copy.module="media_gallery";
    copy.title="Copy Assets to the Gallery Templates";
    copy.description="Copies <pack>/!Renders to TempAssets/!Renders and the newest Unreal export's *_Renders folder to TempAssets/!UnrealRenders, replacing files of the same name.";
    copy.inputSchema={{"type","object"},{"properties",copyProperties},{"required",QJsonArray{"pack_root"}}};
    copy.pathArguments={"pack_root"};
    copy.writesFiles=true;
    copy.requiresConfirmation=true;
    registry.registerTool(copy,copyAssets);

    ToolDescriptor open;
    open.id="media.open_templates";
    open.module="media_gallery";
    open.title="Open PSD Templates";
    open.description="Starts Photoshop with the FAB media gallery template and the all-assets template from the Media Gallery settings.";
    open.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    open.requiresConfirmation=true;
    registry.registerTool(open,openTemplates);

    ToolDescriptor collect;
    collect.id="media.collect_results";
    collect.module="media_gallery";
    collect.title="Copy Gallery Results to the Pack";
    collect.description="Copies the Photoshop export folder (FAB_Media_Gallery-assets) to <pack>/MediaGallery/FAB, replacing files of the same name.";
    collect.inputSchema={{"type","object"},{"properties",copyProperties},{"required",QJsonArray{"pack_root"}}};
    collect.pathArguments={"pack_root"};
    collect.writesFiles=true;
    collect.requiresConfirmation=true;
    registry.registerTool(collect,collectResults);
}
}
