#include "BlenderTools.h"
#include "JobReport.h"
#include "SourceAssetNaming.h"
#include "modules/Projects/PackInspector.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QThread>

namespace MeshFlow::Blender {
namespace {
constexpr int StartupSeconds=300;  // Blender with a full add-on profile can take a while
constexpr int AcceptSeconds=180;   // pipeline.start saves the blend and starts the import

QJsonObject stringProperty(const QString& description) {return {{"type","string"},{"description",description}};}
QJsonObject blendProperty() {return stringProperty("Optional working .blend of a finished pack. Without it the tool uses the Blender worker MeshFlow last started.");}
QJsonObject assetProperty() {
    return {{"description","\"all\", the asset number shown by blender.assets_list, or an exact collection ID"},
            {"oneOf",QJsonArray{QJsonObject{{"type","string"}},QJsonObject{{"type","integer"}}}}};
}
QJsonObject schema(QJsonObject properties,const QStringList& required={}) {
    QJsonObject result{{"type","object"},{"properties",properties}};
    if(!required.isEmpty())result.insert("required",QJsonArray::fromStringList(required));
    return result;
}
bool samePath(const QString& a,const QString& b) {
    return QDir::cleanPath(QFileInfo(a).absoluteFilePath()).compare(QDir::cleanPath(QFileInfo(b).absoluteFilePath()),Qt::CaseInsensitive)==0;
}
QString logTail(const Session& session,int lines=12) {
    QFile file(session.logFile());
    if(!file.open(QIODevice::ReadOnly))return {};
    const auto all=QString::fromUtf8(file.readAll()).split('\n',Qt::SkipEmptyParts);
    return all.mid(qMax(0,all.size()-lines)).join('\n').trimmed();
}

// What MeshFlow's report of the job found, added to a status answer.
void addReport(QJsonObject& data,const JobRecord& record) {
    const QString path=jobReportPath(record.sourceDir,record.jobId);
    if(path.isEmpty())return;
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return;
    const auto report=QJsonDocument::fromJson(file.readAll()).object();
    data.insert("meshflow_report",path);
    data.insert("verdict",report.value("verdict"));
    data.insert("problems",report.value("problems"));
}

// Waits for session.json of a freshly started worker. Empty on success, otherwise why not.
QString waitForSession(const Session& session,qint64 pid,ToolContext& context) {
    QElapsedTimer timer;
    timer.start();
    while(timer.elapsed()<StartupSeconds*1000) {
        if(session.info())return {};
        if(!processAlive(pid)) {
            const auto tail=logTail(session);
            return QStringLiteral("Blender exited during start-up.%1").arg(tail.isEmpty()?QString():QStringLiteral("\n")+tail);
        }
        if(context.isCancelled())return QStringLiteral("Cancelled");
        ToolProgress p;
        p.current=QStringLiteral("Starting Blender… %1 s").arg(timer.elapsed()/1000);
        context.progress(p);
        QThread::msleep(500);
    }
    return QStringLiteral("Blender did not start the AI Retopo bridge within %1 s. Console log: %2").arg(StartupSeconds).arg(session.logFile());
}

// The worker for asset and operator tools: the last one, if it is alive and has the
// requested project open, otherwise a new Blender opening `blend`.
std::optional<Session> ensureWorker(JobStore& store,const QString& blend,ToolContext& context,QString* error) {
    const auto worker=store.worker();
    const Session last(worker.value("session_dir").toString());
    const qint64 pid=worker.value("pid").toInteger();
    if(!last.root().isEmpty() && processAlive(pid)) {
        if(const auto info=last.info(); info && last.heartbeatAge(nowUnix())<120) {
            const auto open=info->value("blend").toString();
            if(blend.isEmpty() || (!open.isEmpty() && samePath(open,blend)))return last;
        }
    }
    if(blend.isEmpty()) {
        *error=QStringLiteral("No Blender worker is running. Pass `blend` (the working .blend of a finished pack) or start the pipeline first.");
        return std::nullopt;
    }
    if(!QFileInfo(blend).isFile() || QFileInfo(blend).suffix().compare("blend",Qt::CaseInsensitive)!=0) {
        *error=QStringLiteral("Not a .blend file: %1").arg(blend);
        return std::nullopt;
    }
    const QString sessionDir=createSessionDirectory(error);
    if(sessionDir.isEmpty())return std::nullopt;
    context.info(QStringLiteral("Starting Blender for %1").arg(QDir::toNativeSeparators(blend)));
    const auto launch=launchWorker(WorkerConfig::load(),sessionDir,blend);
    if(!launch.error.isEmpty()) {*error=launch.error;return std::nullopt;}
    store.setWorker(sessionDir,launch.pid,QDir::toNativeSeparators(blend));
    const Session session(sessionDir);
    if(const auto failure=waitForSession(session,launch.pid,context);!failure.isEmpty()) {*error=failure;return std::nullopt;}
    if(const auto info=session.info())store.setWorker(sessionDir,info->value("pid").toInteger(launch.pid),QDir::toNativeSeparators(blend));
    return session;
}

// Submits one bridge request and waits for a terminal state, or for `running` when the
// action starts a long Blender job (then the caller polls blender.job_status).
ToolResult bridgeCall(const QString& storeDir,const QString& action,QJsonObject arguments,ToolContext& context,int waitSeconds) {
    JobStore store(storeDir);
    const QString blend=arguments.take("blend").toString();
    QString error;
    const auto session=ensureWorker(store,blend,context,&error);
    if(!session)return ToolResult::failure(error);
    const QString id=newJobId();
    if(const auto failure=session->submit(id,action,arguments);!failure.isEmpty())return ToolResult::failure(failure);
    const qint64 pid=store.worker().value("pid").toInteger();
    QElapsedTimer timer;
    timer.start();
    QJsonObject status;
    while(true) {
        status=session->status(id);
        const auto state=status.value("state").toString();
        if(state==QLatin1String("completed"))return ToolResult::success({{"job_id",id},{"state",state},{"result",status.value("result")}});
        if(state==QLatin1String("failed"))return ToolResult::failure(status.value("error").toString(QStringLiteral("Blender reported a failure")),status);
        if(state==QLatin1String("dispatched"))
            return ToolResult::success({{"job_id",id},{"state",state},{"result",status.value("result")},
                                        {"note","Blender opened a dialog or modal tool. Check Blender before any follow-up."}});
        if(state==QLatin1String("running") || state==QLatin1String("paused"))
            return ToolResult::success({{"job_id",id},{"state",state},{"session_dir",session->root()},
                                        {"note","The job is running in Blender; poll blender.job_status with this job_id."}});
        if(!processAlive(pid))return ToolResult::failure(QStringLiteral("Blender exited before taking the request"),status);
        if(context.isCancelled())return ToolResult::cancel({{"job_id",id},{"note","Stopped waiting; the request may still run in Blender."}});
        if(timer.elapsed()>waitSeconds*1000)
            return ToolResult::success({{"job_id",id},{"state",state},{"note","Blender has not answered yet; poll blender.job_status."}});
        QThread::msleep(300);
    }
}

ToolResult preparePack(const QJsonObject& args,ToolContext& context) {
    const QFileInfo source(args.value("source_dir").toString());
    if(!source.isAbsolute() || !source.isDir())
        return ToolResult::failure(QStringLiteral("Choose an existing absolute pack folder."));
    QString error;
    const QString directory=createSessionDirectory(&error);
    if(directory.isEmpty())return ToolResult::failure(error);
    const auto launch=launchWorker(WorkerConfig::load(),directory,{},true);
    if(!launch.error.isEmpty())return ToolResult::failure(launch.error);
    const Session session(directory);
    if(const auto failure=waitForSession(session,launch.pid,context);!failure.isEmpty()) {
        terminateProcess(launch.pid);
        return ToolResult::failure(failure);
    }
    const auto info=session.info().value_or(QJsonObject{});
    if(!info.value("capabilities").toArray().contains(QStringLiteral("pack.prepare"))) {
        terminateProcess(launch.pid);
        return ToolResult::failure(QStringLiteral("Install an AI Retopo Toolkit version with pack preparation."));
    }
    const QString id=newJobId();
    const auto failure=session.submit(id,QStringLiteral("pack.prepare"),{{"source_dir",source.absoluteFilePath()}});
    if(!failure.isEmpty()) {
        terminateProcess(launch.pid);
        return ToolResult::failure(failure);
    }
    QElapsedTimer timer;
    timer.start();
    while(timer.elapsed()<120000) {
        const auto status=session.status(id);
        const auto state=status.value("state").toString();
        if(state==QLatin1String("completed") || state==QLatin1String("failed")) {
            terminateProcess(launch.pid);
            if(state==QLatin1String("failed"))return ToolResult::failure(status.value("error").toString(),status);
            const auto naming = normalizeSourceAssets(source.absoluteFilePath());
            QJsonObject result{{"job_id",id},{"session_dir",directory},{"layout",status.value("result")},
                               {"naming",naming.data}};
            if (!naming.error.isEmpty())
                return ToolResult::failure("Blender prepared the pack, but source asset naming failed. " + naming.error, result);
            QFile layout(QDir(source.absoluteFilePath()).filePath("pack.layout.json"));
            if (layout.open(QIODevice::ReadOnly)) {
                const auto document = QJsonDocument::fromJson(layout.readAll());
                if (document.isObject()) result["layout"] = document.object();
            }
            return ToolResult::success(result);
        }
        if(!processAlive(launch.pid))return ToolResult::failure(QStringLiteral("Blender closed during pack preparation."),status);
        if(context.isCancelled())return ToolResult::cancel({{"job_id",id},{"session_dir",directory}});
        QThread::msleep(300);
    }
    return ToolResult::failure(QStringLiteral("Blender has not finished pack preparation. Check the worker log."),
                               {{"job_id",id},{"session_dir",directory}});
}

ToolResult pipelineStart(const QString& storeDir,const QJsonObject& args,ToolContext& context) {
    const auto config=WorkerConfig::load();
    if(const auto issues=config.problems();!issues.isEmpty())return ToolResult::failure(issues.join('\n'));
    const QString source=QDir::toNativeSeparators(QDir::cleanPath(args.value("source_dir").toString().trimmed()));
    const QString format=args.value("import_format").toString(QStringLiteral("AUTO"));
    const QString name=normalizeAssetName(args.contains("asset_name")?args.value("asset_name").toString():defaultAssetName(source));
    const auto check=checkSource(source,name,format);
    if(!check.errors.isEmpty())return ToolResult::failure(check.errors.join('\n'),{{"meshes",QJsonArray::fromStringList(check.meshes)}});
    // Start Phase 2 dialog choices; omitted keys keep the dialog's defaults.
    const auto options=PipelineOptions::fromJson(args.value("options").toObject());
    if(const auto issues=options.problems();!issues.isEmpty())return ToolResult::failure(issues.join('\n'));

    JobStore store(storeDir);
    if(auto active=store.active();active && !isTerminal(active->state)) {
        const auto current=refreshJob(store,*active);
        if(!isTerminal(current.state))
            return ToolResult::failure(QStringLiteral("A Blender pipeline is already running (%1). Wait for it to finish or close that Blender.").arg(current.assetName));
    }
    QString error;
    const QString sessionDir=createSessionDirectory(&error);
    if(sessionDir.isEmpty())return ToolResult::failure(error);

    JobRecord record;
    record.jobId=newJobId();
    record.sessionDir=sessionDir;
    record.sourceDir=source;
    record.assetName=name;
    record.importFormat=format;
    record.blendPath=check.blendPath;
    record.options=options.toJson();
    record.startedAt=nowUnix();
    context.info(QStringLiteral("Pack %1: %2 source mesh(es), asset name %3").arg(source).arg(check.meshes.size()).arg(name));
    context.info(QStringLiteral("Phase 2: %1").arg(options.summary()));
    const auto launch=launchWorker(config,sessionDir,check.prepared?check.blendPath:QString());
    if(!launch.error.isEmpty())return ToolResult::failure(launch.error);
    record.pid=launch.pid;
    store.save(record,true);
    store.setWorker(sessionDir,launch.pid,{});
    context.info(QStringLiteral("Blender started (pid %1). Waiting for the AI Retopo bridge…").arg(launch.pid));

    const Session session(sessionDir);
    if(const auto failure=waitForSession(session,launch.pid,context);!failure.isEmpty()) {
        record.state=context.isCancelled()?JobState::Interrupted:JobState::Failed;
        record.error=failure;
        record.finishedAt=nowUnix();
        if(context.isCancelled())terminateProcess(launch.pid);
        store.save(record);
        store.emitEvent(eventTypeFor(record.state),record,completionPayload(record));
        return context.isCancelled()?ToolResult::cancel(record.toJson()):ToolResult::failure(failure,record.toJson());
    }
    if(const auto info=session.info();info && info->value("pid").toInteger()>0)record.pid=info->value("pid").toInteger();
    store.setWorker(sessionDir,record.pid,{});

    const auto info=session.info().value_or(QJsonObject{});
    if(!info.value("capabilities").toArray().contains(QStringLiteral("pipeline.lod_settings"))) {
        record.options.remove("lod_preset");
        record.options.remove("render_lods");
        context.info(QStringLiteral("This add-on version uses its own LOD and LOD render settings."));
    }
    if(!info.value("capabilities").toArray().contains(QStringLiteral("pipeline.start_options"))) {
        // Older workers refuse unknown keys. Dropping a changed choice would silently ignore it.
        const auto defaults=PipelineOptions{}.toJson();
        QStringList changed;
        for(const auto& key:PipelineOptions::startOptionKeys()) {
            if(record.options.contains(key) && defaults.contains(key) && record.options.value(key)!=defaults.value(key))changed<<key;
            record.options.remove(key);
        }
        if(!changed.isEmpty()) {
            terminateProcess(record.pid);
            record.state=JobState::Failed;
            record.error=QStringLiteral("This add-on version cannot take these start options from MeshFlow: %1. "
                                        "Update AI Retopo Toolkit or restore their defaults.").arg(changed.join(", "));
            record.finishedAt=nowUnix();
            store.save(record);
            return ToolResult::failure(record.error,record.toJson());
        }
    }
    if(!info.value("capabilities").toArray().contains(QStringLiteral("pipeline.resize"))) {
        // Silently skipping a requested resize would deliver assets of the wrong size.
        if(options.resize) {
            terminateProcess(record.pid);
            record.state=JobState::Failed;
            record.error=QStringLiteral("This add-on version cannot resize from MeshFlow. Update AI Retopo Toolkit or switch Resize Before LODs off.");
            record.finishedAt=nowUnix();
            store.save(record);
            return ToolResult::failure(record.error,record.toJson());
        }
        record.options.remove("resize");
    }
    QJsonObject request{{"source_dir",source},{"asset_name",name},{"import_format",format},{"options",record.options}};
    // After MeshFlow's full reset the blend still holds the old asset collections.
    if(check.prepared && Projects::loadProjectFile(source).value("scene_reset_pending").toBool()) {
        if(!info.value("capabilities").toArray().contains(QStringLiteral("pipeline.reset_scene"))) {
            terminateProcess(record.pid);
            record.state=JobState::Failed;
            record.error=QStringLiteral("This pack was reset: update AI Retopo Toolkit so it can clear the old collections in the blend.");
            record.finishedAt=nowUnix();
            store.save(record);
            return ToolResult::failure(record.error,record.toJson());
        }
        request.insert("reset_scene",true);
    }
    if(const auto failure=session.submit(record.jobId,QStringLiteral("pipeline.start"),request);!failure.isEmpty()) {
        record.state=JobState::Failed;
        record.error=failure;
        store.save(record);
        return ToolResult::failure(failure,record.toJson());
    }
    record.state=JobState::Pending;
    store.save(record);
    context.info(QStringLiteral("Job %1 submitted to Blender.").arg(record.jobId));

    QElapsedTimer timer;
    timer.start();
    while(true) {
        record=refreshJob(store,record);
        if(record.state!=JobState::Pending && record.state!=JobState::Launching)break;
        if(timer.elapsed()>AcceptSeconds*1000)break; // still pending: the monitor keeps watching
        if(context.isCancelled())break;            // stop waiting only; the job stays tracked
        QThread::msleep(500);
    }
    const QJsonObject data{{"job_id",record.jobId},{"state",toString(record.state)},{"blend",record.blendPath},
                           {"session_dir",record.sessionDir},{"pid",record.pid},{"asset_name",record.assetName}};
    if(record.state==JobState::Failed || record.state==JobState::Interrupted)return ToolResult::failure(record.error,data);
    if(store.worker().value("session_dir").toString()==sessionDir)store.setWorker(sessionDir,record.pid,record.blendPath);
    return ToolResult::success(data);
}

ToolResult pipelineStatus(const QString& storeDir,const QJsonObject& args) {
    JobStore store(storeDir);
    const QString id=args.value("job_id").toString();
    const auto directory=args.value("session_dir").toString();
    if(!directory.isEmpty()) {
        if(!isValidJobId(id))return ToolResult::failure(QStringLiteral("session_dir requires a valid pipeline job_id"));
        const QFileInfo sessionDir(directory);
        if(!sessionDir.isAbsolute() || !sessionDir.isDir())
            return ToolResult::failure(QStringLiteral("The Blender session directory must be an existing absolute path."));
        const auto absolute=QDir::cleanPath(sessionDir.absoluteFilePath());
        const auto statusPath=QDir(absolute).filePath(QStringLiteral("jobs/%1/status.json").arg(id));
        const auto infoPath=QDir(absolute).filePath(QStringLiteral("session.json"));
        // The granted directory is the caller's boundary. Read only the two protocol files.
        if(QFileInfo(statusPath).canonicalFilePath()!=statusPath || QFileInfo(infoPath).canonicalFilePath()!=infoPath)
            return ToolResult::failure(QStringLiteral("The pipeline status or session file is missing or linked."));
        const Session session(absolute);
        const auto info=session.info();
        const auto status=session.status(id);
        if(!info || info->value("protocol").toInt()!=Protocol || status.value("protocol").toInt()!=Protocol
           || status.value("id").toString()!=id || status.value("action").toString()!=QLatin1String("pipeline.start"))
            return ToolResult::failure(QStringLiteral("The directory does not contain the requested Blender pipeline job."));
        const auto pid=info->value("pid").toInteger();
        const auto observation=observe(*info,true,status,processAlive(pid),nowUnix());
        JobRecord record;
        record.jobId=id;
        record.sessionDir=absolute;
        record.pid=pid;
        record.sourceDir=status.value("source_dir").toString();
        record.assetName=status.value("asset_name").toString();
        record.blendPath=status.value("blend").toString(info->value("blend").toString());
        record.options=status.value("options").toObject();
        record.lastStatus=status;
        record.state=observation.state;
        record.error=status.value("error").toString();
        auto data=record.toJson();
        data.insert("message",observation.message);
        data.insert("stalled",observation.stalled);
        data.insert("heartbeat_age",observation.heartbeatAge);
        return ToolResult::success(data);
    }
    auto record=id.isEmpty()?store.active():store.job(id);
    if(!record)return ToolResult::failure(id.isEmpty()?QStringLiteral("No Blender pipeline has been started yet."):QStringLiteral("Unknown job %1").arg(id));
    Observation observation;
    const auto current=refreshJob(store,*record,&observation);
    auto data=current.toJson();
    addReport(data,current);
    data.insert("message",observation.message);
    data.insert("stalled",observation.stalled);
    data.insert("heartbeat_age",observation.heartbeatAge);
    return ToolResult::success(data);
}

ToolResult jobStatus(const QString& storeDir,const QJsonObject& args) {
    const QString id=args.value("job_id").toString();
    if(!isValidJobId(id))return ToolResult::failure(QStringLiteral("job_id must be 32 lowercase hex characters"));
    JobStore store(storeDir);
    if(store.job(id))return pipelineStatus(storeDir,args);
    const auto worker=store.worker();
    const Session session(worker.value("session_dir").toString());
    auto status=session.status(id);
    const bool alive=processAlive(worker.value("pid").toInteger());
    status.insert("worker_alive",alive);
    if(!alive && status.value("state").toString()!=QLatin1String("completed") && status.value("state").toString()!=QLatin1String("failed"))
        status.insert("note","Blender exited before this job finished");
    return ToolResult::success(status);
}
}

JobRecord refreshJob(JobStore& store,JobRecord record,Observation* out) {
    if(isTerminal(record.state)) {
        if(out) {out->state=record.state;out->message=record.error;out->status=record.lastStatus;}
        return record;
    }
    const Session session(record.sessionDir);
    const auto info=session.info();
    if(info && info->value("pid").toInteger()>0)record.pid=info->value("pid").toInteger();
    const auto status=session.status(record.jobId);
    auto observation=observe(info.value_or(QJsonObject{}),info.has_value(),status,processAlive(record.pid),nowUnix());
    // Before the request is submitted the job is still launching, whatever the session says.
    if(record.state==JobState::Launching && observation.state==JobState::Pending)observation.state=JobState::Launching;
    if(out)*out=observation;
    const QString before=QString::fromUtf8(QJsonDocument(record.lastStatus).toJson(QJsonDocument::Compact));
    const JobState previous=record.state;
    record.state=observation.state;
    if(status.value("state").toString()!=QLatin1String("pending"))record.lastStatus=status;
    const bool changed=previous!=record.state || before!=QString::fromUtf8(QJsonDocument(record.lastStatus).toJson(QJsonDocument::Compact));
    if(isTerminal(record.state)) {
        record.finishedAt=nowUnix();
        if(record.state!=JobState::Completed)record.error=observation.message;
    }
    if(changed)store.save(record);
    if(isTerminal(record.state)) {
        writeJobReport(record);
        if(record.state==JobState::Completed) {
            // The finished run's blend is clean again.
            const QString pack=QDir::fromNativeSeparators(record.sourceDir);
            if(auto project=Projects::loadProjectFile(pack);project.contains("scene_reset_pending")) {
                project.remove("scene_reset_pending");
                QString ignored;
                Projects::saveProjectFile(pack,project,&ignored);
            }
        }
        store.emitEvent(eventTypeFor(record.state),record,completionPayload(record));
    }
    return record;
}

void registerTools(ToolRegistry& registry,const QString& storeDir) {
    {
        ToolDescriptor d;
        d.id="blender.prepare_pack";
        d.module="blender";
        d.title="Prepare Blender Pack";
        d.description="Organize source folders and archives in !SourceFiles, name the references and save the Blender user startup scene as the working blend.";
        d.inputSchema=schema({{"source_dir",stringProperty("New pack folder")}},{"source_dir"});
        d.pathArguments={"source_dir"};
        d.writesFiles=true;
        d.requiresConfirmation=true;
        registry.registerTool(d,[](const QJsonObject& a,ToolContext& c){return preparePack(a,c);});
    }
    {
        ToolDescriptor d;
        d.id="blender.normalize_source_assets";
        d.module="blender";
        d.title="Normalize Source Asset Names";
        d.description="Rename prepared asset folders and GLBs in !SourceFiles and update their manifest references.";
        d.inputSchema=schema({{"source_dir",stringProperty("Prepared pack folder")},
                              {"dry_run",QJsonObject{{"type","boolean"},{"default",false}}}},{"source_dir"});
        d.pathArguments={"source_dir"};
        d.writesFiles=true;
        d.requiresConfirmation=true;
        registry.registerTool(d,[](const QJsonObject& args,ToolContext&) {
            const auto result = normalizeSourceAssets(args.value("source_dir").toString(), args.value("dry_run").toBool());
            return result.error.isEmpty() ? ToolResult::success(result.data) : ToolResult::failure(result.error, result.data);
        });
    }
    {
        ToolDescriptor d;
        d.id="blender.pipeline_start";
        d.module="blender";
        d.title="Start Blender Pipeline";
        d.description="Start Blender with AI Retopo Toolkit and run Phase 1 (import, remesh, UV, saves) and Phase 2 (restore, LODs, rename, export, render) "
                      "for a fresh pack folder. The working .blend and all output are written into source_dir.";
        d.inputSchema=schema({{"source_dir",stringProperty("Pack folder with the source meshes (subfolders included)")},
                              {"asset_name",stringProperty("Asset name; default: folder name without leading/trailing '!' and spaces")},
                              {"import_format",QJsonObject{{"type","string"},{"enum",QJsonArray::fromStringList(importFormats())},{"description","Source mesh format, AUTO = all supported"}}},
                              {"options",QJsonObject{{"type","object"},{"description","Start Phase 2 dialog choices. Omitted keys use the dialog defaults: Unreal Export + ZBrush, skip rebake, Resize Before LODs to 3 m, FBX + GLB"},{"properties",QJsonObject{
                                  {"preset",QJsonObject{{"type","string"},{"enum",QJsonArray{"UNREAL","UNREAL_ZBRUSH"}},{"description","Unreal Export, or Unreal Export + ZBrush (resculpt, rebake, ZTL)"}}},
                                  {"skip_rebake",QJsonObject{{"type","boolean"},{"description","UNREAL_ZBRUSH only: skip the Retopo_01 / Resculpting_01 rebake"}}},
                                  {"topology_guard_high",QJsonObject{{"type","boolean"},{"description","UNREAL_ZBRUSH only: Topology Guard on the HIGH remesh"}}},
                                  {"engine",QJsonObject{{"type","string"},{"enum",QJsonArray{"FAB","UNITY"}}}},
                                  {"lod_preset",QJsonObject{{"type","string"},{"enum",QJsonArray{"simple","standard","detailed","complex","custom"}}}},
                                  {"render_lods",QJsonObject{{"type","boolean"}}},
                                  {"resize",QJsonObject{{"type","boolean"},{"description","Resize Before LODs"}}},
                                  {"resize_height",QJsonObject{{"type","number"},{"description","New height in metres"}}},
                                  {"resize_mode",QJsonObject{{"type","string"},{"enum",QJsonArray{"FIRST_FACTOR","EACH_HEIGHT"}}}},
                                  {"name_index",QJsonObject{{"type","string"},{"description","e.g. \"00\""}}},
                                  {"version_index",QJsonObject{{"type","string"},{"description","e.g. \"01\""}}},
                                  {"export_fbx",QJsonObject{{"type","boolean"}}},{"export_glb",QJsonObject{{"type","boolean"}}},{"export_gltf",QJsonObject{{"type","boolean"}}},
                                  {"glb_mode",QJsonObject{{"type","string"},{"description","COMBINED, SEPARATE, AUTO, ONLY_HIGH, ONLY_LOW, ASSET_POSITIONS or SOURCE_AND_LODS"}}},
                                  {"gltf_mode",QJsonObject{{"type","string"},{"description","COMBINED, SHARED, AUTO, ONLY_HIGH, ONLY_LOW, ASSET_POSITIONS or SOURCE_AND_LODS"}}},
                                  {"glb_embed_textures",QJsonObject{{"type","boolean"}}},{"gltf_embed_textures",QJsonObject{{"type","boolean"}}},
                                  {"temp_cleanup",QJsonObject{{"type","boolean"},{"description","Clean Temporary Files at End"}}},
                                  {"autosave",QJsonObject{{"type","boolean"}}},{"loose_parts",QJsonObject{{"type","boolean"}}},
                                  {"guard_highest",QJsonObject{{"type","boolean"}}},{"uv_repair",QJsonObject{{"type","boolean"}}},
                                  {"fix_source",QJsonObject{{"type","boolean"}}},
                                  {"resculpt_blend",QJsonObject{{"type","boolean"},{"description","UNREAL only: create the Resculpting blend"}}},
                                  {"render",QJsonObject{{"type","boolean"},{"description","Auto Render"}}},{"render_dimensions",QJsonObject{{"type","boolean"}}},
                                  {"fbx_normal_maps",QJsonObject{{"type","string"},{"enum",QJsonArray{"OPENGL","DIRECTX","BOTH"}}}},
                                  {"fbx_smoothing",QJsonObject{{"type","string"},{"enum",QJsonArray{"FACE","EDGE","OFF"}}}}}}}}},
                             {"source_dir"});
        d.pathArguments={"source_dir"};
        d.writesFiles=true;
        d.requiresConfirmation=true;
        registry.registerTool(d,[storeDir](const QJsonObject& a,ToolContext& c){return pipelineStart(storeDir,a,c);});
    }
    {
        ToolDescriptor d;
        d.id="blender.pipeline_status";
        d.module="blender";
        d.title="Blender Pipeline Status";
        d.description="State, progress, reports and errors of a Blender pipeline job. Supply its session directory when using a different MeshFlow profile.";
        d.inputSchema=schema({{"job_id",stringProperty("Optional job id; default: the current pipeline")},
                              {"session_dir",stringProperty("Optional absolute bridge session directory from pipeline_start; requires job_id")}});
        d.pathArguments={"session_dir"};
        registry.registerTool(d,[storeDir](const QJsonObject& a,ToolContext&){return pipelineStatus(storeDir,a);});
    }
    {
        ToolDescriptor d;
        d.id="blender.job_status";
        d.module="blender";
        d.title="Blender Job Status";
        d.description="Status snapshot of any Blender job by id (pipeline or asset job).";
        d.inputSchema=schema({{"job_id",stringProperty("32 lowercase hex characters")}},{"job_id"});
        registry.registerTool(d,[storeDir](const QJsonObject& a,ToolContext&){return jobStatus(storeDir,a);});
    }
    struct Bridged {const char* id;const char* action;const char* title;const char* description;QJsonObject properties;QStringList required;bool writes;int wait;};
    const QList<Bridged> bridged={
        {"blender.assets_list","assets.list","List Assets","Prepared asset collections with their numbers. Call it before routing numbered requests (\"asset 5\").",{},{},false,60},
        {"blender.assets_rerender","assets.rerender","Rerender Assets","Render previews again with Phase 2 Auto Render.",{{"asset",assetProperty()}},{"asset"},true,30},
        {"blender.assets_relod","assets.relod","ReLOD Assets","Rebuild LODs with the current LOD budgets.",{{"asset",assetProperty()}},{"asset"},true,30},
        {"blender.assets_rebake","assets.rebake","ReBake Assets","Bake the prepared MID targets again with the current ReBake settings.",
         {{"asset",assetProperty()},{"options",QJsonObject{{"type","object"},{"description","Booleans: repair_mesh, create_lods, export_selected, delete_current_lods"}}}},{"asset"},true,30},
        {"blender.assets_rename","assets.rename","Rename Assets","Rename and re-export assets.",
         {{"asset",assetProperty()},{"options",QJsonObject{{"type","object"},{"description","asset_name, name_index and version_index"}}}},{"asset","options"},true,30},
        {"blender.assets_reexport","assets.reexport","Reexport Assets",
         "Phase 4 Reexport of AI Retopo Toolkit: export the prepared assets again in the chosen formats and rebuild MeshInfo "
         "(pack MeshInfo.json and MeshInfo_FBX/GLB/GLTF.json) from the current scene. Optional modules run first (ReBake, ReLOD, Resize, Rerender…). "
         "Use it after a fix in Blender, or when a MeshInfo lists fewer assets than the pack has. Omitted options keep the scene's Reexport settings. "
         "Returns a job id; poll blender.job_status.",
         {{"asset",assetProperty()},
          {"options",QJsonObject{{"type","object"},{"properties",QJsonObject{
              {"formats",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"},{"enum",QJsonArray{"FBX","BLEND","GLTF","GLB"}}}},
                                     {"description","Formats to export, e.g. [\"FBX\",\"GLB\",\"GLTF\"]"}}},
              {"modules",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"},{"enum",QJsonArray{"rebake","rename","resize","relod","emission","orm","rerender"}}}},
                                     {"description","Stages before the export; [] = export only"}}},
              {"json",QJsonObject{{"type","boolean"},{"description","Export / update MeshInfo JSON, default true"}}},
              {"clear_output",QJsonObject{{"type","boolean"},{"description","Remove the previous exports of these assets and formats first"}}},
              {"glb_mode",QJsonObject{{"type","string"},{"description","GLB layout, e.g. SEPARATE, COMBINED, ASSET_POSITIONS, SOURCE_AND_LODS"}}},
              {"gltf_mode",QJsonObject{{"type","string"},{"description","GLTF layout, e.g. SHARED, COMBINED, ASSET_POSITIONS, SOURCE_AND_LODS"}}},
              {"glb_embed_textures",QJsonObject{{"type","boolean"}}},{"gltf_embed_textures",QJsonObject{{"type","boolean"}}},
              {"height",QJsonObject{{"type","number"},{"description","New height in metres for the resize module"}}},
              {"resize_mode",QJsonObject{{"type","string"},{"enum",QJsonArray{"FIRST_FACTOR","EACH_HEIGHT"}}}},
              {"render_passes",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"},{"enum",QJsonArray{"assets","dimensions","lods"}}}}}}}}}}},
         {"asset"},true,30},
        {"blender.operators_list","operators.list","Search Operators","Search AI Retopo Toolkit operators by id, label or description.",{{"query",stringProperty("Text to search for")}},{},false,60},
        {"blender.operators_describe","operators.describe","Describe Operator","Parameters, enum values and current poll result of one operator.",{{"operator",stringProperty("Operator id, e.g. object.polygroups_relod")}},{"operator"},false,60},
        {"blender.operator_run","operator.run","Run Operator","Run one toolkit operator in Blender's 3D View.",
         {{"operator",stringProperty("Operator id")},{"parameters",QJsonObject{{"type","object"}}},
          {"mode",QJsonObject{{"type","string"},{"enum",QJsonArray{"EXEC_DEFAULT","INVOKE_DEFAULT"}}}}},{"operator"},true,60},
        {"blender.settings_describe","settings.describe","Describe Settings","List toolkit scene setting groups, or the fields of one group.",{{"group",stringProperty("Optional group, e.g. polygroups_render_settings")}},{},false,60},
        {"blender.settings_set","settings.set","Change Setting","Set one saved scalar toolkit scene setting while Blender is idle.",
         {{"group",stringProperty("Settings group")},{"property",stringProperty("Property id")},{"value",QJsonObject{{"description","New value"}}}},{"group","property","value"},true,60},
        {"blender.scripts_list","scripts.list","List Approved Scripts","Locally approved Python scripts of the worker.",{},{},false,60},
        {"blender.script_run","script.run","Run Approved Script","Run a locally approved script on Blender's main thread.",
         {{"script",stringProperty("Script id from blender.scripts_list")},{"parameters",QJsonObject{{"type","object"}}}},{"script"},true,60},
    };
    for(const auto& tool:bridged) {
        ToolDescriptor d;
        d.id=QString::fromLatin1(tool.id);
        d.module="blender";
        d.title=QString::fromLatin1(tool.title);
        d.description=QString::fromLatin1(tool.description);
        auto properties=tool.properties;
        properties.insert("blend",blendProperty());
        d.inputSchema=schema(properties,tool.required);
        d.pathArguments={"blend"};
        d.writesFiles=tool.writes;
        d.requiresConfirmation=tool.writes;
        const QString action=QString::fromLatin1(tool.action);
        const int wait=tool.wait;
        registry.registerTool(d,[storeDir,action,wait](const QJsonObject& a,ToolContext& c){return bridgeCall(storeDir,action,a,c,wait);});
    }

    // Mesh Check stage: trusted scripts of the add-on (scripts/agent/scripts/manifest.json must be the worker's
    // approved scripts manifest). check = read-only analysis; repair starts a background run, status polls it.
    struct MeshScript {const char* id;const char* script;const char* title;const char* description;QJsonObject properties;bool writes;};
    const QJsonObject names={{"type","array"},{"items",QJsonObject{{"type","string"}}},{"description","Exact MID mesh names; default every _MID mesh of the open blend"}};
    const MeshScript meshScripts[]={
        {"meshcheck.check","mesh.check","Check Meshes","Find dense, crossing, folded and stretched faces of the final MID meshes; writes MeshCheck/*.json and returns a score per mesh (0 = clean).",
         {{"objects",names},{"reference",stringProperty("Optional highpoly object for the inward-normal test")}},false},
        {"meshcheck.repair","mesh.repair","Repair Meshes","Phase 3 of AI Retopo Toolkit: backup, Smart Seams, Final Mesh Retopo, cleanup and Shade Smooth, unwrap, UV overlap fixes, automatic revert when not better, ReBake with LODs and re-export of FBX / GLB / GLTF / blend / JSON. Returns at once; poll meshcheck.status.",
         {{"objects",names},{"angle",QJsonObject{{"type","number"},{"description","Smart Seams angle in degrees, default 30"}}},
          {"target",QJsonObject{{"type","integer"},{"description","Quad count; 0 keeps the current face count"}}},
          {"min_score",QJsonObject{{"type","number"},{"description","Skip meshes below this score, default 5"}}},
          {"force",QJsonObject{{"type","boolean"},{"description","Repair even clean meshes and keep results that did not improve"}}},
          {"rebake",QJsonObject{{"type","boolean"},{"description","Run ReBake with LODs and re-export, default true"}}},
          {"rerender",QJsonObject{{"type","boolean"},{"description","Render the previews again after ReBake, default true"}}},
          {"cleanup",QJsonObject{{"type","boolean"},{"description","Auto Repair and cleanup of stuck vertices, near-zero faces and floating bits after the Retopo, default true"}}},
          {"smooth",QJsonObject{{"type","boolean"},{"description","Shade Smooth before the bake and the LODs, default true"}}},
          {"uv_attempts",QJsonObject{{"type","integer"},{"description","Rounds of UV overlap fixing (cuts into narrow cross-sections, repack), default 3"}}},
          {"uv_fix_only",QJsonObject{{"type","boolean"},{"description","Skip the Retopo: clean, fix UV overlaps, ReBake"}}},
          {"reexport_only",QJsonObject{{"type","boolean"},{"description","Only ReBake with LODs and replace the outputs"}}}},true},
        {"meshcheck.status","mesh.repair_status","Repair Status","State, current step and per-mesh results (before/after score, outcome) of the repair run.",{},false},
    };
    for(const auto& tool:meshScripts) {
        ToolDescriptor d;
        d.id=QString::fromLatin1(tool.id);
        d.module="meshcheck";
        d.title=QString::fromLatin1(tool.title);
        d.description=QString::fromLatin1(tool.description);
        auto properties=tool.properties;
        properties.insert("blend",blendProperty());
        d.inputSchema=schema(properties,{});
        d.pathArguments={"blend"};
        d.writesFiles=tool.writes;
        d.requiresConfirmation=tool.writes;
        const QString script=QString::fromLatin1(tool.script);
        registry.registerTool(d,[storeDir,script](const QJsonObject& a,ToolContext& c){
            QJsonObject parameters=a;
            const auto blend=parameters.take("blend");
            QJsonObject arguments{{"script",script},{"parameters",parameters}};
            if(!blend.isUndefined() && !blend.toString().isEmpty())arguments.insert("blend",blend);
            return bridgeCall(storeDir,QStringLiteral("script.run"),arguments,c,120);
        });
    }
}
}
