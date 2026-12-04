#include "MotionBridge.h"
#include "core/ToolRegistry.h"
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>

namespace MeshFlow::Motion {
namespace {
const QString kExeName=QStringLiteral("MeshFlow Motion.exe");

QString clean(const QString& path) {return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
QJsonObject stringProperty(const QString& description) {return {{"type","string"},{"description",description}};}
QJsonObject boolProperty(const QString& description) {return {{"type","boolean"},{"description",description}};}

// "MeshFlow Motion" entries of the per-user and per-machine uninstall keys (NSIS installer).
QStringList installedExecutables() {
    QStringList found;
    for(const auto& root:{QStringLiteral("HKEY_CURRENT_USER"),QStringLiteral("HKEY_LOCAL_MACHINE")}) {
        QSettings uninstall(root+QStringLiteral("\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall"),QSettings::NativeFormat);
        for(const auto& key:uninstall.childGroups()) {
            uninstall.beginGroup(key);
            const QString name=uninstall.value("DisplayName").toString();
            const QString location=uninstall.value("InstallLocation").toString();
            uninstall.endGroup();
            if(name.startsWith(QStringLiteral("MeshFlow Motion"),Qt::CaseInsensitive) && !location.isEmpty())
                found<<QDir(location).filePath(kExeName);
        }
    }
    return found;
}

QString motionJobsFolder() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("MotionJobs"));
}

QJsonObject readJson(const QString& path) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool writeJson(const QString& path,const QJsonObject& value) {
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly))return false;
    file.write(QJsonDocument(value).toJson(QJsonDocument::Indented));
    return file.commit();
}

LogLevel levelOf(const QString& word) {
    if(word==QLatin1String("error"))return LogLevel::Error;
    if(word==QLatin1String("warning") || word==QLatin1String("warn"))return LogLevel::Warning;
    return LogLevel::Info;
}

QJsonObject packArguments(const QJsonObject& args,const QStringList& keys) {
    QJsonObject out;
    for(const auto& key:keys)if(args.contains(key))out.insert(key,args.value(key));
    return out;
}

ToolResult statusTool(const QJsonObject&,ToolContext&) {return ToolResult::success(motionStatus());}

ToolResult listProfilesTool(const QJsonObject&,ToolContext& context) {
    return runMotionTool(QStringLiteral("motion.list_profiles"),{},{},context);
}

ToolResult inspectTool(const QJsonObject& args,ToolContext& context) {
    const QString pack=clean(args.value("pack_root").toString());
    auto arguments=packArguments(args,{"profile","design"});
    arguments.insert("pack_root",QDir::toNativeSeparators(pack));
    return runMotionTool(QStringLiteral("motion.inspect_pack"),arguments,pack,context);
}

ToolResult galleryRenderTool(const QJsonObject& args,ToolContext& context) {
    const QString pack=clean(args.value("pack_root").toString());
    auto arguments=packArguments(args,{"profile","design","only","force"});
    arguments.insert("pack_root",QDir::toNativeSeparators(pack));
    return runMotionTool(QStringLiteral("motion.gallery_render"),arguments,pack,context);
}

ToolResult videoRenderTool(const QJsonObject& args,ToolContext& context) {
    const QString pack=clean(args.value("pack_root").toString());
    auto arguments=packArguments(args,{"project","template"});
    arguments.insert("pack_root",QDir::toNativeSeparators(pack));
    return runMotionTool(QStringLiteral("motion.video_render"),arguments,pack,context);
}

ToolResult openTool(const QJsonObject& args,ToolContext& context) {
    const QString pack=clean(args.value("pack_root").toString());
    if(const auto problem=openPackInMotion(pack);!problem.isEmpty())return ToolResult::failure(problem);
    context.info(QStringLiteral("MeshFlow Motion opens %1").arg(QDir::toNativeSeparators(pack)));
    return ToolResult::success({{"pack_root",QDir::toNativeSeparators(pack)}});
}
}

MotionConfig MotionConfig::load() {
    QSettings s;
    MotionConfig c;
    c.executable=s.value("motion/executable").toString();
    return c;
}

void MotionConfig::save() const {
    QSettings s;
    s.setValue("motion/executable",executable.trimmed());
}

QStringList candidateExecutables() {
    QStringList list;
    if(const auto env=qEnvironmentVariable("MESHFLOW_MOTION_EXE");!env.isEmpty())list<<env;
    list<<installedExecutables();
    const QString local=qEnvironmentVariable("LOCALAPPDATA");
    for(const auto& folder:{QStringLiteral("MeshFlow Motion"),QStringLiteral("meshflow-motion")}) {
        if(!local.isEmpty())list<<QDir(local).filePath(QStringLiteral("Programs/")+folder+QStringLiteral("/")+kExeName);
        for(const auto* programs:{"ProgramFiles","ProgramW6432"})
            if(const auto root=qEnvironmentVariable(programs);!root.isEmpty())list<<QDir(root).filePath(folder+QStringLiteral("/")+kExeName);
    }
    list.removeDuplicates();
    return list;
}

QString MotionConfig::resolvedExecutable() const {
    if(!executable.trimmed().isEmpty())return QFileInfo(executable.trimmed()).isFile()?clean(executable):QString();
    for(const auto& candidate:candidateExecutables())if(QFileInfo(candidate).isFile())return clean(candidate);
    return {};
}

QJsonObject motionStatus() {
    const auto config=MotionConfig::load();
    const QString exe=config.resolvedExecutable();
    QJsonObject status{{"available",!exe.isEmpty()},{"executable",QDir::toNativeSeparators(exe)},
                       {"configured",QDir::toNativeSeparators(config.executable)}};
    if(exe.isEmpty())
        status.insert("reason",config.executable.isEmpty()
                                   ?QStringLiteral("MeshFlow Motion is not installed (Settings → MeshFlow Motion: choose MeshFlow Motion.exe).")
                                   :QStringLiteral("MeshFlow Motion not found at %1").arg(QDir::toNativeSeparators(config.executable)));
    return status;
}

ToolResult runMotionTool(const QString& tool,const QJsonObject& arguments,const QString& packRoot,ToolContext& context) {
    const QString exe=MotionConfig::load().resolvedExecutable();
    if(exe.isEmpty())return ToolResult::failure(motionStatus().value("reason").toString());

    const QString id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QDir jobs(motionJobsFolder());
    if(!QDir().mkpath(jobs.path()))return ToolResult::failure(QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(jobs.path())));
    const QString requestPath=jobs.filePath(id+QStringLiteral(".request.json"));
    const QString resultPath=jobs.filePath(id+QStringLiteral(".result.json"));
    QJsonObject request{{"tool",tool},{"arguments",arguments},{"approved",true},{"job_id",id},
                        {"result_path",QDir::toNativeSeparators(resultPath)},{"by","ui"}};
    if(!packRoot.isEmpty())request.insert("granted_roots",QJsonArray{QDir::toNativeSeparators(packRoot)});
    if(!writeJson(requestPath,request))return ToolResult::failure(QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(requestPath)));

    QProcess process;
    process.setProgram(exe);
    process.setArguments({QStringLiteral("--agent-request"),QDir::toNativeSeparators(requestPath)});
    process.setWorkingDirectory(QFileInfo(exe).absolutePath());
    process.setProcessChannelMode(QProcess::SeparateChannels);
    process.start();
    if(!process.waitForStarted(30000))
        return ToolResult::failure(QStringLiteral("MeshFlow Motion could not be started: %1").arg(QDir::toNativeSeparators(exe)));
    context.info(QStringLiteral("MeshFlow Motion: %1").arg(tool));

    QByteArray pending;
    const auto drainLog=[&](bool all) {
        pending+=process.readAllStandardError();
        process.readAllStandardOutput();
        int nl;
        while((nl=pending.indexOf('\n'))>=0 || (all && !pending.isEmpty())) {
            const QString line=QString::fromUtf8(nl>=0?pending.left(nl):pending).trimmed();
            pending=nl>=0?pending.mid(nl+1):QByteArray();
            if(line.isEmpty())continue;
            const int space=line.indexOf(' ');
            const QString word=space>0?line.left(space):QString();
            const auto level=levelOf(word);
            context.log(level,(level!=LogLevel::Info || word==QLatin1String("info"))&&space>0?line.mid(space+1):line);
        }
    };
    bool cancelSent=false;
    QDateTime seen;
    QElapsedTimer clock;
    clock.start();
    while(!process.waitForFinished(400)) {
        drainLog(false);
        // Motion writes "queued" right after it reads the request. A Motion without agent mode
        // (before 1.5) opens its window instead and would keep this call waiting forever.
        if(!QFileInfo::exists(resultPath) && clock.elapsed()>60000) {
            process.kill();
            process.waitForFinished(5000);
            return ToolResult::failure(QStringLiteral("MeshFlow Motion at %1 did not answer the request: it needs version 1.5 or newer "
                                                      "(agent mode). Update MeshFlow Motion.").arg(QDir::toNativeSeparators(exe)));
        }
        if(context.isCancelled() && !cancelSent) {
            QFile cancel(resultPath+QStringLiteral(".cancel"));
            if(cancel.open(QIODevice::WriteOnly))cancel.write("cancel");
            cancelSent=true;
            context.warning(QStringLiteral("Cancelling MeshFlow Motion…"));
        }
        const QFileInfo info(resultPath);
        if(info.exists() && info.lastModified()!=seen) {
            seen=info.lastModified();
            const auto state=readJson(resultPath);
            ToolProgress p;
            p.overall=state.value("progress").toDouble();
            p.current=state.value("current").toString();
            context.progress(p);
        }
    }
    drainLog(true);
    const auto state=readJson(resultPath);
    const QString final=state.value("state").toString();
    QJsonObject data=state.value("data").toObject();
    data.insert("motion_job",QDir::toNativeSeparators(resultPath));
    if(final==QLatin1String("done") && state.value("ok").toBool())return ToolResult::success(data);
    if(final==QLatin1String("cancelled") || cancelSent)return ToolResult::cancel(data);
    QString error=state.value("error").toString();
    if(error.isEmpty())
        error=state.isEmpty()?QStringLiteral("MeshFlow Motion stopped without a result (exit code %1)").arg(process.exitCode())
                             :QStringLiteral("MeshFlow Motion: %1").arg(final);
    return ToolResult::failure(error,data);
}

QString openPackInMotion(const QString& packRoot) {
    const QString exe=MotionConfig::load().resolvedExecutable();
    if(exe.isEmpty())return motionStatus().value("reason").toString();
    if(packRoot.isEmpty() || !QFileInfo(packRoot).isDir())return QStringLiteral("Pack folder not found: %1").arg(QDir::toNativeSeparators(packRoot));
    if(!QProcess::startDetached(exe,{QStringLiteral("--open-pack"),QDir::toNativeSeparators(packRoot)},QFileInfo(exe).absolutePath()))
        return QStringLiteral("MeshFlow Motion could not be started: %1").arg(QDir::toNativeSeparators(exe));
    return {};
}

void registerTools(ToolRegistry& registry) {
    const QString note=QStringLiteral(" Runs MeshFlow Motion (Settings → MeshFlow Motion) without a window.");
    const QJsonObject pack{{"pack_root",stringProperty("Finished asset pack, e.g. D:/Work/3D Stocks/3D Asset Packs/!FinalAssetPacks/05_Small_Lava_Rocks")}};
    auto galleryProperties=pack;
    galleryProperties.insert("profile",stringProperty("Platform profile, default fab (motion.list_profiles)"));
    galleryProperties.insert("design",QJsonObject{{"type","string"},{"enum",QJsonArray{"v1","v2"}},
                                                   {"description","Gallery design; default — the pack's setting in MeshFlow Motion, else v1"}});

    ToolDescriptor status;
    status.id="motion.status";
    status.module="media_gallery";
    status.title="MeshFlow Motion Status";
    status.description="Whether MeshFlow Motion is installed and which MeshFlow Motion.exe PM uses. Read-only.";
    status.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    registry.registerTool(status,statusTool);

    ToolDescriptor profiles;
    profiles.id="motion.list_profiles";
    profiles.module="media_gallery";
    profiles.title="Motion Gallery Profiles";
    profiles.description="MeshFlow Motion's platform profiles (Fab …): size, limits, slides per design. Read-only."+note;
    profiles.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    registry.registerTool(profiles,listProfilesTool);

    ToolDescriptor inspect;
    inspect.id="motion.inspect_pack";
    inspect.module="media_gallery";
    inspect.title="Inspect Pack in MeshFlow Motion";
    inspect.description="The pack as MeshFlow Motion sees it and its gallery in <pack>/Output/MediaGallery/<platform>: every slide "
                        "fresh, stale or missing, skipped slides with the reason, the design. Renders nothing; refreshes "
                        "Motion's cache in <pack>/MeshFlowMotion."+note;
    inspect.inputSchema={{"type","object"},{"properties",galleryProperties},{"required",QJsonArray{"pack_root"}}};
    inspect.pathArguments={"pack_root"};
    registry.registerTool(inspect,inspectTool);

    auto renderProperties=galleryProperties;
    renderProperties.insert("only",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"}}},{"description","Render only these slide ids"}});
    renderProperties.insert("force",boolProperty("Render every slide again (default: only changed ones)"));
    ToolDescriptor render;
    render.id="motion.gallery_render";
    render.module="media_gallery";
    render.title="Render Media Gallery with MeshFlow Motion";
    render.description="Renders the pack's Fab gallery into <pack>/Output/MediaGallery/FAB (only changed slides unless force), "
                       "writes gallery.manifest.json and records the run in the pack journal. Marketplace uploads this folder."+note;
    render.inputSchema={{"type","object"},{"properties",renderProperties},{"required",QJsonArray{"pack_root"}}};
    render.pathArguments={"pack_root"};
    render.writesFiles=true;
    registry.registerTool(render,galleryRenderTool);

    auto videoProperties=pack;
    videoProperties.insert("project",stringProperty("Motion project file; default — the pack's own project (created on first run)"));
    ToolDescriptor video;
    video.id="motion.video_render";
    video.module="media_gallery";
    video.title="Render Promo Video with MeshFlow Motion";
    video.description="Renders the pack's promo video into <pack>/Output/MediaGallery/Video and records the run in the pack journal."+note;
    video.inputSchema={{"type","object"},{"properties",videoProperties},{"required",QJsonArray{"pack_root"}}};
    video.pathArguments={"pack_root"};
    video.writesFiles=true;
    registry.registerTool(video,videoRenderTool);

    ToolDescriptor open;
    open.id="motion.open_pack";
    open.module="media_gallery";
    open.title="Open Pack in MeshFlow Motion";
    open.description="Opens the pack in MeshFlow Motion's Media Gallery window (a running Motion is reused).";
    open.inputSchema={{"type","object"},{"properties",pack},{"required",QJsonArray{"pack_root"}}};
    open.pathArguments={"pack_root"};
    registry.registerTool(open,openTool);
}
}
