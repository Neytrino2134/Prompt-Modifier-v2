#include "PackageBuilderTools.h"
#include "ArchiveValidator.h"
#include "PackageBuildJob.h"
#include "PackagePresets.h"
#include "PackageScanner.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>

namespace MeshFlow::Package {
namespace {
QJsonObject stringProperty(const QString& description) {return {{"type","string"},{"description",description}};}
QJsonObject settingsProperties() {
    return {
        {"project_root",stringProperty("Root folder of the finished project, e.g. D:/Assets/Desert_Stones")},
        {"output_dir",stringProperty("Folder for the archives (default: <project_root>/Output). Never packed itself.")},
        {"name_prefix",stringProperty("Name prefix, e.g. Pack. Full name = <name_prefix>_<package_index>_<package_name>, empty parts skipped")},
        {"package_index",stringProperty("Package index, e.g. 01 (default with an empty package_name: the leading number of the folder name)")},
        {"package_name",stringProperty("Package name, e.g. Desert_Rocks (default: project folder name without its leading index)")},
        {"name_template",stringProperty("Archive name template; placeholders {project_name} (full name), {name_prefix}, {package_index}, {name}, {format}, {date}")},
        {"compression_level",QJsonObject{{"type","integer"},{"minimum",0},{"maximum",9},{"description","0 = store, 1..9 = deflate"}}},
        {"preserve_structure",QJsonObject{{"type","boolean"},{"description","Keep the category folder as the archive's root folder"}}},
        {"overwrite_existing",QJsonObject{{"type","boolean"},{"description","Replace archives that already exist"}}},
        {"exclude_temporary",QJsonObject{{"type","boolean"},{"description","Apply the exclusion list"}}},
        {"exclusions",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"}}},{"description","Patterns: 'Saved/' folders, '*.tmp' files"}}},
        {"clear_mesh_temp",QJsonObject{{"type","boolean"},{"description","MeshFlow pack: move !ZBrush/Mesh (temporary ZTL export meshes) to the Recycle Bin after a build without failures"}}},
    };
}
BuildSettings settingsFrom(const QJsonObject& args) {
    auto settings=BuildSettings::fromJson(args);
    if(!args.contains("exclusions"))settings.exclusions=defaultExclusions();
    if(settings.outputDirectory.isEmpty() && !settings.projectRoot.isEmpty())settings.outputDirectory=PackageScanner::defaultOutputDirectory(settings.projectRoot);
    return settings;
}

ToolResult scanProject(const QJsonObject& args,ToolContext& context) {
    const auto settings=settingsFrom(args);
    if(settings.projectRoot.isEmpty())return ToolResult::failure(QStringLiteral("project_root is required."));
    QMap<QString,QString> overrides;
    const auto overrideJson=args.value("overrides").toObject();
    for(auto it=overrideJson.begin();it!=overrideJson.end();++it)overrides.insert(it.key(),it.value().toString());
    std::optional<QStringList> include;
    if(args.contains("categories")) {include=QStringList{};for(const auto& c:args.value("categories").toArray())*include<<c.toString();}
    context.info(QStringLiteral("Scanning %1").arg(settings.projectRoot));
    const auto result=PackageScanner::scan(settings,overrides,include,context.cancelFlag);
    if(context.isCancelled())return ToolResult::cancel();
    for(const auto& n:result.notes)context.info(n);
    for(const auto& w:result.warnings)context.warning(w);
    int found=0;
    for(const auto& p:result.packages)found+=p.found;
    context.info(QStringLiteral("Found %1 of %2 categories").arg(found).arg(result.packages.size()));
    if(!QFileInfo(result.projectRoot).isDir())return ToolResult::failure(result.warnings.value(0),result.toJson());
    return ToolResult::success(result.toJson());
}

// !ZBrush/Mesh holds the intermediate meshes of the ZTL export. It goes to the Recycle
// Bin only after a build without failures and only when !ZBrush/ZTL has .ztl files.
QJsonObject clearMeshTemp(const BuildSettings& settings,const BuildOutcome& outcome,ToolContext& context) {
    const QString folder=meshTempFolder(settings.projectRoot);
    QJsonObject result{{"folder",QDir::toNativeSeparators(folder)},{"cleared",false}};
    const auto keep=[&](const QString& reason) {
        result.insert("reason",reason);
        context.warning(QStringLiteral("!ZBrush/Mesh kept: %1").arg(reason));
        return result;
    };
    if(!QFileInfo(folder).isDir() || QFileInfo(folder).isSymLink())return keep(QStringLiteral("there is no !ZBrush/Mesh folder"));
    if(outcome.cancelled || !outcome.errors.isEmpty() || outcome.failed()>0)return keep(QStringLiteral("the build did not finish without failures"));
    const QDir ztl(QDir(settings.projectRoot).filePath(QStringLiteral("!ZBrush/ZTL")));
    if(!ztl.exists() || ztl.entryList({"*.ztl"},QDir::Files).isEmpty())return keep(QStringLiteral("!ZBrush/ZTL has no .ztl files, the ZBrush export may be unfinished"));
    qint64 bytes=0,files=0;
    QDirIterator it(folder,QDir::Files|QDir::Hidden|QDir::System|QDir::NoSymLinks,QDirIterator::Subdirectories);
    while(it.hasNext()) {it.next();bytes+=it.fileInfo().size();++files;}
    QString trashed;
    if(!QFile::moveToTrash(folder,&trashed))return keep(QStringLiteral("it could not be moved to the Recycle Bin"));
    result.insert("cleared",true);
    result.insert("bytes",double(bytes));
    result.insert("files",double(files));
    if(!trashed.isEmpty())result.insert("trash_path",trashed);
    context.info(QStringLiteral("!ZBrush/Mesh moved to the Recycle Bin: %1 files, %2").arg(files).arg(formatBytes(bytes)));
    return result;
}

ToolResult buildArchives(const QJsonObject& args,ToolContext& context) {
    const auto settings=settingsFrom(args);
    if(settings.projectRoot.isEmpty())return ToolResult::failure(QStringLiteral("project_root is required."));
    QList<PackageSource> packages;
    for(const auto& value:args.value("packages").toArray()) {
        const auto p=value.toObject();
        packages<<PackageSource{p.value("category").toString(),p.value("source_folder").toString()};
    }
    if(!args.contains("packages")) {
        // No explicit selection: everything the scan would include.
        std::optional<QStringList> include;
        if(args.contains("categories")) {include=QStringList{};for(const auto& c:args.value("categories").toArray())*include<<c.toString();}
        for(const auto& p:PackageScanner::scan(settings,{},include,context.cancelFlag).packages)
            if(p.include)packages<<PackageSource{p.category,p.sourceFolder};
    }
    const auto outcome=PackageBuildJob::run(settings,packages,context);
    auto data=outcome.toJson();
    if(settings.clearMeshTemp)data.insert("mesh_temp",clearMeshTemp(settings,outcome,context));
    if(outcome.cancelled)return ToolResult::cancel(data);
    if(!outcome.errors.isEmpty())return ToolResult::failure(outcome.errors.join('\n'),data);
    if(outcome.failed()>0)return ToolResult::failure(QStringLiteral("%1 of %2 archives were not built.").arg(outcome.failed()).arg(outcome.archives.size()),data);
    return ToolResult::success(data);
}

ToolResult validateArchives(const QJsonObject& args,ToolContext& context) {
    QStringList archives;
    for(const auto& a:args.value("archives").toArray())archives<<a.toString();
    if(archives.isEmpty())return ToolResult::failure(QStringLiteral("archives is required."));
    ValidationExpectations expect;
    expect.forbiddenFolderNames<<args.value("output_folder_name").toString(QStringLiteral("Output"));
    QStringList exclusions=defaultExclusions();
    if(args.contains("exclusions")) {exclusions.clear();for(const auto& e:args.value("exclusions").toArray())exclusions<<e.toString();}
    // Without the source project at hand only file patterns (*.tmp, *.blend1) are
    // checked: folder rules such as Saved/ depend on context (Unreal Content/Saved is user data).
    QStringList filePatterns;
    for(const auto& pattern:exclusions)if(!pattern.trimmed().endsWith('/'))filePatterns<<pattern;
    ExclusionRules temporaryFiles(filePatterns,true);
    expect.temporaryRules=temporaryFiles;
    if(args.contains("large_archive_bytes"))expect.largeArchiveBytes=qint64(args.value("large_archive_bytes").toDouble());
    QJsonArray reports;
    int failed=0;
    for(int i=0;i<archives.size();++i) {
        if(context.isCancelled())return ToolResult::cancel({{"reports",reports}});
        ToolProgress p;p.overall=double(i)/archives.size();p.current=QFileInfo(archives[i]).fileName();p.filesDone=i;p.filesTotal=archives.size();
        context.progress(p);
        const auto report=ArchiveValidator::validate(archives[i],expect,context.cancelFlag);
        if(report.cancelled)return ToolResult::cancel({{"reports",reports}});
        failed+=!report.ok;
        context.log(report.ok?LogLevel::Info:LogLevel::Error,QStringLiteral("%1: %2").arg(QFileInfo(archives[i]).fileName(),
            report.ok?QStringLiteral("OK — %1 files, CRC verified").arg(report.fileEntries):report.errors.join("; ")));
        for(const auto& w:report.warnings)context.warning(QStringLiteral("%1: %2").arg(QFileInfo(archives[i]).fileName(),w));
        reports.append(report.toJson());
    }
    ToolProgress done;done.overall=1;done.filesDone=archives.size();done.filesTotal=archives.size();
    context.progress(done);
    const QJsonObject data{{"reports",reports},{"failed",failed}};
    return failed?ToolResult::failure(QStringLiteral("%1 archive(s) failed validation.").arg(failed),data):ToolResult::success(data);
}
}

void registerTools(ToolRegistry& registry) {
    auto scanSchema=settingsProperties();
    scanSchema.insert("overrides",QJsonObject{{"type","object"},{"description","Category key -> source folder chosen manually"},
                                               {"additionalProperties",QJsonObject{{"type","string"}}}});
    scanSchema.insert("categories",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"},{"enum",QJsonArray::fromStringList(categoryKeys())}}},
                                                {"description","Categories to mark for inclusion (default: all found)"}});
    ToolDescriptor scan;
    scan.id="package.scan_project";
    scan.module="package_builder";
    scan.title="Scan Project";
    scan.description="Finds the package folders of a project and reports file counts, sizes and warnings. Classic layout: Blender, ZBrush, FBX, GLB, glTF, Unreal, Previews. MeshFlow pack: !Blend final lowpoly, Generated highpoly and Resculpting (Multires), !Unreal/FBX, !Unreal/GLB, !Unreal/GLTF, !ZBrush/ZTL. Read-only.";
    scan.inputSchema={{"type","object"},{"properties",scanSchema},{"required",QJsonArray{"project_root"}}};
    scan.pathArguments={"project_root","output_dir"};
    registry.registerTool(scan,scanProject);

    auto buildSchema=settingsProperties();
    buildSchema.insert("packages",QJsonObject{{"type","array"},{"description","Packages to build (default: every package the scan includes)"},
        {"items",QJsonObject{{"type","object"},{"properties",QJsonObject{{"category",QJsonObject{{"type","string"},{"enum",QJsonArray::fromStringList(categoryKeys())}}},
                                                                     {"source_folder",stringProperty("Category folder to pack")}}},
                             {"required",QJsonArray{"category","source_folder"}}}}});
    ToolDescriptor build;
    build.id="package.build_archives";
    build.module="package_builder";
    build.title="Build Archives";
    build.description="Builds one ZIP per package, validates each one and only then moves it to its final name. Never changes source files.";
    build.inputSchema={{"type","object"},{"properties",buildSchema},{"required",QJsonArray{"project_root"}}};
    build.pathArguments={"project_root","output_dir","packages[].source_folder"};
    build.writesFiles=true;
    build.requiresConfirmation=true;
    registry.registerTool(build,buildArchives);

    ToolDescriptor validate;
    validate.id="package.validate_archives";
    validate.module="package_builder";
    validate.title="Validate Archives";
    validate.description="Opens existing ZIP archives, reads every entry to verify CRC-32 and checks for temporary files and a nested Output folder. Read-only.";
    validate.inputSchema={{"type","object"},{"properties",QJsonObject{
        {"archives",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"}}},{"description","Archive paths"}}},
        {"output_folder_name",stringProperty("Folder name that must not appear in the archive (default Output)")},
        {"exclusions",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"}}}}},
        {"large_archive_bytes",QJsonObject{{"type","number"}}}}},
        {"required",QJsonArray{"archives"}}};
    validate.pathArguments={"archives[]"};
    registry.registerTool(validate,validateArchives);
}
}
