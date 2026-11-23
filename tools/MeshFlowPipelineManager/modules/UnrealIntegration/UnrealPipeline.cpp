#include "UnrealPipeline.h"
#include "core/ToolRegistry.h"
#include "modules/PackageBuilder/PackageTypes.h"
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QUrl>

namespace MeshFlow::Unreal {
namespace {
QString clean(const QString& path) {return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
QStringList listSetting(QSettings& s,const char* key,const QStringList& fallback) {
    if(!s.contains(QLatin1String(key)))return fallback;
    QStringList values=s.value(QLatin1String(key)).toStringList();
    values.removeAll(QString());
    return values;
}
}

UnrealConfig UnrealConfig::load() {
    UnrealConfig c;
    QSettings s;
    s.beginGroup(QStringLiteral("unreal"));
    c.uePort=s.value("ue_port",c.uePort).toInt();
    c.uefnPort=s.value("uefn_port",c.uefnPort).toInt();
    c.uefnProject=QDir::fromNativeSeparators(s.value("uefn_project").toString().trimmed());
    c.format=s.value("format",c.format).toString();
    c.variants=s.value("variants",c.variants).toString();
    c.images=listSetting(s,"images",c.images);
    c.lod=s.value("lod",c.lod).toInt();
    c.viewModes=listSetting(s,"view_modes",c.viewModes);
    c.diagnosticTargets=listSetting(s,"diagnostic_targets",c.diagnosticTargets);
    c.finalize=s.value("finalize",c.finalize).toBool();
    c.smartNormals=s.value("smart_normals",c.smartNormals).toBool();
    if(c.uePort<1 || c.uePort>65535)c.uePort=8000;
    if(c.uefnPort<1 || c.uefnPort>65535)c.uefnPort=8001;
    return c;
}
void UnrealConfig::save() const {
    QSettings s;
    s.beginGroup(QStringLiteral("unreal"));
    s.setValue("ue_port",uePort);
    s.setValue("uefn_port",uefnPort);
    s.setValue("uefn_project",uefnProject);
    s.setValue("format",format);
    s.setValue("variants",variants);
    // An empty list is stored as one empty entry so "no images" survives a reload.
    s.setValue("images",images.isEmpty()?QStringList{QString()}:images);
    s.setValue("lod",lod);
    s.setValue("view_modes",viewModes.isEmpty()?QStringList{QString()}:viewModes);
    s.setValue("diagnostic_targets",diagnosticTargets.isEmpty()?QStringList{QString()}:diagnosticTargets);
    s.setValue("finalize",finalize);
    s.setValue("smart_normals",smartNormals);
}
QJsonObject UnrealConfig::ueOptions(const QString& packRoot,const QString& operation) const {
    QJsonObject o{{"source",QDir::fromNativeSeparators(clean(packRoot))},{"format",format},{"variants",variants},
                  {"operation",operation},{"smart_normals",smartNormals}};
    if(operation==QLatin1String("prepare"))o.insert("finalize",finalize);
    if(operation!=QLatin1String("delivery")) {
        o.insert("images",QJsonArray::fromStringList(images));
        if(images.contains(QStringLiteral("selected")))o.insert("lod",lod);
        o.insert("view_modes",QJsonArray::fromStringList(viewModes));
        o.insert("diagnostic_targets",QJsonArray::fromStringList(viewModes.isEmpty()?QStringList():diagnosticTargets));
    }
    return o;
}
QJsonObject UnrealConfig::uefnOptions(const QString& packRoot) const {
    return {{"source",QDir::fromNativeSeparators(clean(packRoot))},{"project",QDir::fromNativeSeparators(uefnProject)},
            {"format",format},{"variants",variants},{"smart_normals",smartNormals},{"port",uefnPort}};
}

McpClient::McpClient(int port):m_port(port) {}

QJsonObject McpClient::request(const QString& method,const QJsonObject& params,int timeoutMs,QString* error) {
    error->clear();
    QNetworkAccessManager manager;
    manager.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/mcp").arg(m_port)));
    req.setHeader(QNetworkRequest::ContentTypeHeader,QStringLiteral("application/json"));
    req.setRawHeader("Accept","application/json, text/event-stream");
    if(!m_session.isEmpty())req.setRawHeader("Mcp-Session-Id",m_session);
    const QJsonObject body{{"jsonrpc","2.0"},{"id",++m_sequence},{"method",method},{"params",params}};
    QNetworkReply* reply=manager.post(req,QJsonDocument(body).toJson(QJsonDocument::Compact));
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer,&QTimer::timeout,&loop,&QEventLoop::quit);
    QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    timer.start(timeoutMs);
    loop.exec();
    if(!reply->isFinished()) {
        reply->abort();reply->deleteLater();
        *error=QStringLiteral("Unreal MCP on port %1 did not answer %2 in %3 s.").arg(m_port).arg(method).arg(timeoutMs/1000);
        return {};
    }
    const int code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray session=reply->rawHeader("Mcp-Session-Id");
    if(!session.isEmpty())m_session=session;
    QByteArray bytes=reply->readAll();
    const QString netError=reply->errorString();
    reply->deleteLater();
    if(code==0) {*error=QStringLiteral("No Unreal MCP server on port %1 (%2).").arg(m_port).arg(netError);return {};}
    // Streamable HTTP may answer as an event stream: the JSON-RPC message is the last "data:" line.
    if(bytes.startsWith("event:") || bytes.startsWith("data:") || bytes.contains("\ndata:")) {
        QByteArray last;
        for(const auto& line:bytes.split('\n'))if(line.startsWith("data:"))last=line.mid(5).trimmed();
        bytes=last;
    }
    const auto doc=QJsonDocument::fromJson(bytes);
    if(code>=400 && !doc.isObject()) {*error=QStringLiteral("Unreal MCP answered HTTP %1: %2").arg(code).arg(QString::fromUtf8(bytes.left(300)));return {};}
    const QJsonObject json=doc.object();
    if(json.contains("error")) {*error=json.value("error").toObject().value("message").toString(QStringLiteral("MCP error"));return {};}
    return json.value("result").toObject();
}

bool McpClient::initialize(QString* error,int timeoutMs) {
    request(QStringLiteral("initialize"),{{"protocolVersion","2024-11-05"},{"capabilities",QJsonObject{}},
                                          {"clientInfo",QJsonObject{{"name","MeshFlow"},{"version","0.1"}}}},timeoutMs,error);
    return error->isEmpty();
}

QJsonValue McpClient::callTool(const QString& toolset,const QString& tool,const QJsonObject& arguments,int timeoutMs,QString* error) {
    const auto result=request(QStringLiteral("tools/call"),{{"name","call_tool"},{"arguments",QJsonObject{
        {"toolset_name",toolset},{"tool_name",tool},{"arguments",arguments}}}},timeoutMs,error);
    if(!error->isEmpty())return {};
    const QString text=result.value("content").toArray().at(0).toObject().value("text").toString();
    if(result.value("isError").toBool()) {*error=text.isEmpty()?QStringLiteral("%1 failed in Unreal.").arg(tool):text;return {};}
    const auto outer=QJsonDocument::fromJson(text.toUtf8()).object();
    const QJsonValue value=outer.contains("returnValue")?outer.value("returnValue"):QJsonValue(outer);
    if(value.isString()) {
        const auto inner=QJsonDocument::fromJson(value.toString().toUtf8());
        if(inner.isObject())return inner.object();
        if(inner.isArray())return inner.array();
    }
    return value;
}

bool isFinished(const QString& status) {
    return !status.isEmpty() && status!=QLatin1String("running") && status!=QLatin1String("queued");
}

QJsonObject inspectExports(const QString& packRoot) {
    QJsonObject data;
    const QString pack=clean(packRoot);
    QString finalProject;
    for(const auto& part:{QStringLiteral("!Unreal"),QStringLiteral("FinalProject")}) {
        const QString base=finalProject.isEmpty()?pack:finalProject;
        finalProject.clear();
        if(base.isEmpty())break;
        for(const auto& f:QDir(base).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot))
            if(f.fileName().compare(part,Qt::CaseInsensitive)==0) {finalProject=clean(f.absoluteFilePath());break;}
        if(finalProject.isEmpty())break;
    }
    data.insert("final_project",QDir::toNativeSeparators(finalProject));
    static const QRegularExpression stamped(QStringLiteral(R"(^(.+)_(Unreal|UEFN)_(\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2})$)"),QRegularExpression::CaseInsensitiveOption);
    QJsonObject latest;
    QJsonArray all;
    if(!finalProject.isEmpty()) {
        for(const auto& folder:QDir(finalProject).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)) {
            const auto m=stamped.match(folder.fileName());
            if(!m.hasMatch())continue;
            const QString kind=m.captured(2).compare("UEFN",Qt::CaseInsensitive)==0?QStringLiteral("UEFN"):QStringLiteral("Unreal");
            QJsonArray zips,infos;
            qint64 zipBytes=0;
            for(const auto& f:QDir(folder.absoluteFilePath()).entryInfoList(QDir::Files,QDir::Name)) {
                if(f.suffix().compare("zip",Qt::CaseInsensitive)==0) {zips.append(f.fileName());zipBytes+=f.size();}
                if(f.fileName().startsWith("ProjectInfo",Qt::CaseInsensitive))infos.append(f.fileName());
            }
            int renders=0;
            for(const auto& d:QDir(folder.absoluteFilePath()).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot))
                if(d.fileName().endsWith("_Renders",Qt::CaseInsensitive)) {
                    QDirIterator it(d.absoluteFilePath(),{"*.png","*.jpg","*.mp4"},QDir::Files,QDirIterator::Subdirectories);
                    while(it.hasNext()) {it.next();++renders;}
                }
            const QJsonObject row{{"kind",kind},{"folder",QDir::toNativeSeparators(folder.absoluteFilePath())},{"name",folder.fileName()},
                                  {"stamp",m.captured(3)},{"zips",zips},{"zip_bytes",double(zipBytes)},{"project_info",infos},{"renders",renders}};
            all.append(row);
            if(!zips.isEmpty() && row.value("stamp").toString()>latest.value(kind).toObject().value("stamp").toString())latest.insert(kind,row);
        }
    }
    data.insert("exports",all);
    data.insert("latest",latest);
    return data;
}

namespace {
QJsonObject stringProperty(const QString& d) {return {{"type","string"},{"description",d}};}

bool connectUe(McpClient& client,ToolContext& context,QString* error) {
    if(!client.initialize(error)) {
        *error=QStringLiteral("Unreal Editor is not reachable over MCP (%1). Open the UE 5.9 project with Asset Pack Pipeline, Unreal MCP and "
                              "Toolset Registry enabled; if MCP does not start by itself, run ModelContextProtocol.StartServer 8000 in its console.").arg(*error);
        return false;
    }
    Q_UNUSED(context);
    return true;
}

ToolResult readinessTool(const QJsonObject&,ToolContext& context) {
    const auto config=UnrealConfig::load();
    McpClient ue(config.uePort);
    QString error;
    QJsonObject data{{"ue_port",config.uePort},{"uefn_port",config.uefnPort},{"uefn_project",QDir::toNativeSeparators(config.uefnProject)}};
    if(!connectUe(ue,context,&error)) {data.insert("ue_connected",false);return ToolResult::failure(error,data);}
    data.insert("ue_connected",true);
    const auto ready=ue.pipeline(QStringLiteral("readiness"),{},20000,&error);
    if(!error.isEmpty()) {
        data.insert("pipeline_available",false);
        return ToolResult::failure(QStringLiteral("Unreal MCP answers, but the MESHFLOW toolset does not: %1. Enable Unreal MCP Tool Search and the Asset Pack Pipeline plugin.").arg(error),data);
    }
    data.insert("pipeline_available",true);
    data.insert("readiness",ready.toObject());
    McpClient uefn(config.uefnPort);
    QString uefnError;
    data.insert("uefn_connected",uefn.initialize(&uefnError,3000));
    data.insert("uefn_project_exists",!config.uefnProject.isEmpty() && QFileInfo(config.uefnProject).isFile());
    return ToolResult::success(data);
}

ToolResult planTool(const QJsonObject& args,ToolContext& context) {
    const auto config=UnrealConfig::load();
    const QString pack=args.value("pack_root").toString();
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    const bool uefnPlan=args.value("target").toString()==QLatin1String("uefn");
    McpClient ue(config.uePort);
    QString error;
    if(!connectUe(ue,context,&error))return ToolResult::failure(error);
    QJsonObject options=uefnPlan?config.uefnOptions(pack):config.ueOptions(pack,args.value("operation").toString(QStringLiteral("prepare")));
    if(uefnPlan && config.uefnProject.isEmpty())return ToolResult::failure(QStringLiteral("Choose the dedicated .uefnproject for this pack first."));
    context.info(QStringLiteral("Preflight %1: %2").arg(uefnPlan?QStringLiteral("UEFN Source"):QStringLiteral("UE workflow"),
                                                        QString::fromUtf8(QJsonDocument(options).toJson(QJsonDocument::Compact))));
    const auto plan=ue.pipeline(uefnPlan?QStringLiteral("plan_uefn_export"):QStringLiteral("plan_ue_workflow"),
                                {{"options_json",QString::fromUtf8(QJsonDocument(options).toJson(QJsonDocument::Compact))}},180000,&error).toObject();
    if(!error.isEmpty())return ToolResult::failure(error,{{"options",options}});
    const auto plans=plan.value("plans").toObject();
    for(auto it=plans.begin();it!=plans.end();++it) {
        const auto p=it.value().toObject();
        context.info(QStringLiteral("%1: %2 meshes, %3 LOD(s) each, %4 conflict(s), %5 source error(s), %6 source warning(s)").arg(it.key())
            .arg(p.value("meshes").toInt()).arg(p.value("lods_per_mesh").toInt()).arg(p.value("conflicts").toArray().size())
            .arg(p.value("source_errors").toArray().size()).arg(p.value("source_warning_count").toInt()));
    }
    QJsonObject data=plan;
    data.insert("options",options);
    if(!plan.value("ready").toBool())return ToolResult::failure(QStringLiteral("Preflight is not ready: see conflicts and source errors."),data);
    return ToolResult::success(data);
}

// Starts a workflow and polls workflow_status until it ends. Unreal MCP may refuse polls during heavy work.
ToolResult runWorkflow(McpClient& ue,const QString& startTool,const QJsonObject& options,bool cancellable,ToolContext& context) {
    QString error;
    const QString optionsJson=QString::fromUtf8(QJsonDocument(options).toJson(QJsonDocument::Compact));
    context.info(QStringLiteral("%1 %2").arg(startTool,optionsJson));
    auto started=ue.pipeline(startTool,{{"options_json",optionsJson}},300000,&error).toObject();
    if(!error.isEmpty())return ToolResult::failure(error,{{"options",options}});
    if(!started.value("started").toBool()) {
        QString why=started.value("error").toString();
        if(why.isEmpty())why=started.value("ready").toBool()?QStringLiteral("Unreal did not start the workflow."):QStringLiteral("Preflight is not ready: see conflicts and source errors.");
        return ToolResult::failure(why,started);
    }
    const QString jobId=started.value("job_id").toString();
    const auto steps=started.value("steps").toArray();
    context.info(QStringLiteral("Started job %1 (%2 steps).").arg(jobId).arg(steps.size()));
    if(started.contains("log_path"))context.info(QStringLiteral("Log: %1").arg(started.value("log_path").toString()));
    QString lastStage;
    QJsonObject record=started;
    QElapsedTimer sinceAnswer;
    sinceAnswer.start();
    bool cancelSent=false;
    QElapsedTimer sinceCancel;
    int stageIndex=0;
    while(true) {
        if(context.isCancelled()) {
            record.insert("job_id",jobId);
            if(!cancellable) {
                context.warning(QStringLiteral("MeshFlow stopped following job %1; the UEFN export keeps running. Check its log.").arg(jobId));
                return ToolResult::cancel(record);
            }
            if(!cancelSent) {
                QString e;
                ue.pipeline(QStringLiteral("cancel_ue_workflow"),{{"job_id",jobId}},30000,&e);
                context.warning(e.isEmpty()?QStringLiteral("Cancel requested; Unreal stops at the next safe boundary."):QStringLiteral("Cancel failed: %1").arg(e));
                cancelSent=true;
                sinceCancel.start();
            } else if(sinceCancel.elapsed()>60000) {
                context.warning(QStringLiteral("Unreal is still finishing job %1; it stops at its next safe boundary.").arg(jobId));
                return ToolResult::cancel(record);
            }
        }
        QThread::msleep(3000);
        QString e;
        const auto status=ue.pipeline(QStringLiteral("workflow_status"),{{"job_id",jobId}},20000,&e).toObject();
        if(!e.isEmpty()) {
            if(sinceAnswer.elapsed()>15*60*1000)return ToolResult::failure(QStringLiteral("Unreal has not answered workflow_status for 15 min (%1). Job %2 may still run; check Unreal.").arg(e,jobId),record);
            continue;   // the editor is busy; ask again
        }
        sinceAnswer.restart();
        record=status;
        const QString stage=status.value("stage").toString();
        if(!stage.isEmpty() && stage!=lastStage) {
            lastStage=stage;
            ++stageIndex;
            context.info(QStringLiteral("Stage: %1").arg(stage));
        }
        ToolProgress p;
        p.current=stage;
        p.overall=steps.isEmpty()?0:qMin(0.99,double(qMax(0,stageIndex-1))/double(steps.size()));
        context.progress(p);
        const QString state=status.value("status").toString();
        if(!isFinished(state))continue;
        record.insert("job_id",jobId);
        if(state==QLatin1String("passed"))return ToolResult::success(record);
        if(state==QLatin1String("cancelled"))return ToolResult::cancel(record);
        QString message=status.value("error").toString();
        if(state==QLatin1String("partial"))message=QStringLiteral("Partial result: %1").arg(message.isEmpty()?QStringLiteral("some files were saved, see the report"):message);
        return ToolResult::failure(message.isEmpty()?QStringLiteral("Workflow ended as %1.").arg(state):message,record);
    }
}

ToolResult runUeTool(const QJsonObject& args,ToolContext& context) {
    const auto config=UnrealConfig::load();
    const QString pack=args.value("pack_root").toString();
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    const QString operation=args.value("operation").toString(QStringLiteral("prepare"));
    if(!QStringList{"prepare","render","delivery"}.contains(operation))return ToolResult::failure(QStringLiteral("operation must be prepare, render or delivery"));
    McpClient ue(config.uePort);
    QString error;
    if(!connectUe(ue,context,&error))return ToolResult::failure(error);
    auto result=runWorkflow(ue,QStringLiteral("start_ue_workflow"),config.ueOptions(pack,operation),true,context);
    result.data.insert("exports",inspectExports(pack));
    return result;
}

ToolResult runUefnTool(const QJsonObject& args,ToolContext& context) {
    const auto config=UnrealConfig::load();
    const QString pack=args.value("pack_root").toString();
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    if(config.uefnProject.isEmpty() || !QFileInfo(config.uefnProject).isFile())
        return ToolResult::failure(QStringLiteral("Choose the dedicated .uefnproject for this pack (UEFN project: %1).")
                                       .arg(config.uefnProject.isEmpty()?QStringLiteral("not set"):QDir::toNativeSeparators(config.uefnProject)));
    McpClient ue(config.uePort);
    QString error;
    if(!connectUe(ue,context,&error))return ToolResult::failure(error);
    context.info(QStringLiteral("UEFN Source into %1; the exporter starts UEFN if port %2 is closed and waits for the project's map.")
                     .arg(QDir::toNativeSeparators(config.uefnProject)).arg(config.uefnPort));
    if(context.isCancelled())return ToolResult::cancel();
    // UEFN exports run in a separate process and have no cancel command.
    auto result=runWorkflow(ue,QStringLiteral("start_uefn_export"),config.uefnOptions(pack),false,context);
    result.data.insert("exports",inspectExports(pack));
    return result;
}

ToolResult exportsTool(const QJsonObject& args,ToolContext&) {return ToolResult::success(inspectExports(args.value("pack_root").toString()));}

// --- Fortnite play-test session through UEFN's own SessionToolset (UEFN MCP, port 8001) ---
const QString kSessionToolset=QStringLiteral("ValkyrieFortniteToolset.SessionToolset");
const QString kPythonToolset=QStringLiteral("editor_toolset.toolsets.python_scripting.PythonScriptingTools");

QString sessionCall(McpClient& uefn,const QString& tool,const QJsonObject& args,int timeoutMs,QString* error) {
    const auto value=uefn.callTool(kSessionToolset,tool,args,timeoutMs,error);
    return value.isString()?value.toString():QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
}

// The project and map open in UEFN, read through its Python scripting tool.
QJsonObject openUefnProject(McpClient& uefn,QString* error) {
    static const QString probe=QStringLiteral(
        "import json\nlibrary = getattr(unreal, 'ValkyrieProjectLibrary', None)\n"
        "handle = library.get_main_project() if library else None\n"
        "world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()\n"
        "print(json.dumps({'file': library.get_project_file_name(handle) if library and library.is_project_handle_valid(handle) else '', "
        "'world': world.get_path_name() if world else ''}))\n");
    QString e;
    uefn.callTool(kPythonToolset,QStringLiteral("read_me"),{},15000,&e);
    const auto value=uefn.callTool(kPythonToolset,QStringLiteral("execute_python"),
                                   {{"script",QJsonObject{{"language","Python"},{"content",probe}}}},30000,error);
    if(!error->isEmpty())return {};
    // execute_python returns the printed text; the JSON is its last line.
    QString text=value.isString()?value.toString():QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
    const auto lines=text.split('\n',Qt::SkipEmptyParts);
    for(auto it=lines.crbegin();it!=lines.crend();++it) {
        const auto doc=QJsonDocument::fromJson(it->trimmed().toUtf8());
        if(doc.isObject())return doc.object();
    }
    if(value.isObject() && value.toObject().contains("file"))return value.toObject();
    *error=QStringLiteral("Could not read the open UEFN project: %1").arg(text.left(200));
    return {};
}

bool connectUefn(McpClient& uefn,int port,QString* error) {
    if(uefn.initialize(error,5000))return true;
    *error=QStringLiteral("UEFN is not reachable over MCP on port %1 (%2). Open the pack's UEFN project and type "
                          "ModelContextProtocol.StartServer %1 in the UEFN console.").arg(port).arg(*error);
    return false;
}

ToolResult fortniteStatusTool(const QJsonObject&,ToolContext&) {
    const auto config=UnrealConfig::load();
    McpClient uefn(config.uefnPort);
    QString error;
    if(!connectUefn(uefn,config.uefnPort,&error))return ToolResult::failure(error,{{"uefn_connected",false}});
    QJsonObject data{{"uefn_connected",true}};
    data.insert("session",sessionCall(uefn,QStringLiteral("GetSessionStatus"),{},30000,&error));
    data.insert("game",sessionCall(uefn,QStringLiteral("GetGameState"),{},30000,&error));
    QString e;
    const auto open=openUefnProject(uefn,&e);
    data.insert("open_project",QDir::toNativeSeparators(open.value("file").toString()));
    data.insert("open_map",open.value("world").toString());
    data.insert("expected_project",QDir::toNativeSeparators(config.uefnProject));
    if(!error.isEmpty())return ToolResult::failure(error,data);
    return ToolResult::success(data);
}

ToolResult fortniteSessionTool(const QJsonObject& args,ToolContext& context) {
    const auto config=UnrealConfig::load();
    const QString action=args.value("action").toString(QStringLiteral("start"));
    McpClient uefn(config.uefnPort);
    QString error;
    if(!connectUefn(uefn,config.uefnPort,&error))return ToolResult::failure(error);
    QJsonObject data{{"action",action}};
    if(action==QLatin1String("stop")) {
        data.insert("stop_game",sessionCall(uefn,QStringLiteral("StopGame"),{},60000,&error));
        error.clear();
        data.insert("stop_session",sessionCall(uefn,QStringLiteral("StopSession"),{},120000,&error));
        if(!error.isEmpty())return ToolResult::failure(error,data);
        context.info(QStringLiteral("Session stopped: %1").arg(data.value("stop_session").toString()));
        return ToolResult::success(data);
    }
    // Upload only the pack's own project: the open UEFN project must be the configured one.
    const auto open=openUefnProject(uefn,&error);
    if(!error.isEmpty())return ToolResult::failure(error);
    const QString openFile=QDir::cleanPath(open.value("file").toString());
    data.insert("open_project",QDir::toNativeSeparators(openFile));
    data.insert("open_map",open.value("world").toString());
    if(config.uefnProject.isEmpty() || openFile.compare(QDir::cleanPath(config.uefnProject),Qt::CaseInsensitive)!=0)
        return ToolResult::failure(QStringLiteral("UEFN has %1 open, not the pack's project %2. Open the right project first.")
                                       .arg(openFile.isEmpty()?QStringLiteral("no project"):QDir::toNativeSeparators(openFile),QDir::toNativeSeparators(config.uefnProject)),data);
    if(open.value("world").toString().isEmpty())return ToolResult::failure(QStringLiteral("Open the project's map in UEFN first."),data);
    const auto poll=[&](const QString& tool,const QString& wanted,int minutes,const QString& label)->bool {
        QElapsedTimer t;t.start();
        QString last;
        while(t.elapsed()<minutes*60000) {
            if(context.isCancelled())return false;
            QThread::msleep(4000);
            QString e;
            const QString state=sessionCall(uefn,tool,{},30000,&e);
            if(!e.isEmpty())continue;   // the editor is busy cooking or uploading; ask again
            if(state!=last) {last=state;context.info(QStringLiteral("%1: %2").arg(label,state));}
            ToolProgress p;p.current=QStringLiteral("%1: %2").arg(label,state);context.progress(p);
            if(state.compare(wanted,Qt::CaseInsensitive)==0)return true;
        }
        return false;
    };
    if(action==QLatin1String("push")) {
        data.insert("push",sessionCall(uefn,QStringLiteral("PushChanges"),{{"bVerseOnly",false}},600000,&error));
        if(!error.isEmpty())return ToolResult::failure(error,data);
        context.info(QStringLiteral("PushChanges: %1").arg(data.value("push").toString()));
        return ToolResult::success(data);
    }
    context.info(QStringLiteral("Uploading %1 and launching a play-in-client session (private play-test, nothing is published).").arg(QFileInfo(openFile).fileName()));
    const QString started=sessionCall(uefn,QStringLiteral("StartSession"),{},600000,&error);
    data.insert("start_session",started);
    if(!error.isEmpty()) {
        // A long upload can outlive the RPC: the session status tells whether it went on.
        context.warning(QStringLiteral("StartSession did not answer (%1); following the session status.").arg(error));
        error.clear();
    } else context.info(QStringLiteral("StartSession: %1").arg(started));
    if(context.isCancelled())return ToolResult::cancel(data);
    if(!poll(QStringLiteral("GetSessionStatus"),QStringLiteral("Connected"),20,QStringLiteral("Session"))) {
        if(context.isCancelled())return ToolResult::cancel(data);
        return ToolResult::failure(QStringLiteral("The Fortnite session did not reach Connected in 20 min; check UEFN and the Fortnite client."),data);
    }
    data.insert("session","Connected");
    if(args.value("start_game").toBool(true)) {
        QString gameState=sessionCall(uefn,QStringLiteral("GetGameState"),{},30000,&error);
        error.clear();
        if(gameState.compare(QLatin1String("Running"),Qt::CaseInsensitive)!=0) {
            data.insert("start_game",sessionCall(uefn,QStringLiteral("StartGame"),{},300000,&error));
            if(!error.isEmpty()) {context.warning(QStringLiteral("StartGame did not answer (%1); following the game state.").arg(error));error.clear();}
        }
        if(!poll(QStringLiteral("GetGameState"),QStringLiteral("Running"),10,QStringLiteral("Game"))) {
            if(context.isCancelled())return ToolResult::cancel(data);
            return ToolResult::failure(QStringLiteral("The session is connected but the match did not reach Running in 10 min."),data);
        }
        data.insert("game","Running");
    }
    // Client-side errors are evidence for the play-test report, not a failure by themselves.
    const auto log=uefn.callTool(kSessionToolset,QStringLiteral("GetClientLogEntries"),{{"pattern","Error"},{"maxResults",50}},60000,&error);
    if(error.isEmpty()) {
        data.insert("client_errors",log);
        const auto entries=log.toObject().value("Entries").toArray().size()+log.toObject().value("entries").toArray().size();
        context.info(QStringLiteral("Client log: %1 line(s) matching Error.").arg(entries));
    }
    return ToolResult::success(data);
}

ToolResult openWindowTool(const QJsonObject&,ToolContext& context) {
    const auto config=UnrealConfig::load();
    McpClient ue(config.uePort);
    QString error;
    if(!connectUe(ue,context,&error))return ToolResult::failure(error);
    const auto result=ue.pipeline(QStringLiteral("open_window"),{},30000,&error);
    if(!error.isEmpty())return ToolResult::failure(error);
    return ToolResult::success(result.toObject());
}
}

void registerTools(ToolRegistry& registry) {
    const QJsonObject pack{{"pack_root",stringProperty("Asset pack folder, e.g. D:/Work/3D Stocks/3D Asset Packs/!FinalAssetPacks/02_Stylized_Desert_Rocks_Red")}};
    const QString settingsNote=QStringLiteral(" Format, variants, images and the UEFN project come from the Unreal Integration settings (Quick Start).");

    ToolDescriptor ready;
    ready.id="unreal.readiness";ready.module="unreal";ready.title="Unreal Connection";
    ready.description="Checks Unreal MCP (port 8000), the MESHFLOW Asset Pack Pipeline toolset, the active job and whether UEFN MCP (port 8001) answers. Read-only.";
    ready.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    registry.registerTool(ready,readinessTool);

    auto planProperties=pack;
    planProperties.insert("operation",QJsonObject{{"type","string"},{"enum",QJsonArray{"prepare","render","delivery"}}});
    planProperties.insert("target",QJsonObject{{"type","string"},{"enum",QJsonArray{"ue","uefn"}},{"description","ue (default) or uefn"}});
    ToolDescriptor plan;
    plan.id="unreal.plan";plan.module="unreal";plan.title="Unreal Preflight";
    plan.description="Preflights the pack in Unreal (meshes, LODs, conflicts, source errors) without importing anything."+settingsNote;
    plan.inputSchema={{"type","object"},{"properties",planProperties},{"required",QJsonArray{"pack_root"}}};
    plan.pathArguments={"pack_root"};
    registry.registerTool(plan,planTool);

    auto runProperties=pack;
    runProperties.insert("operation",QJsonObject{{"type","string"},{"enum",QJsonArray{"prepare","render","delivery"}},
        {"description","prepare: import, scenes, renders and (finalize) the verified UE project ZIP + ProjectInfoUE; render: PNGs from prepared meshes; delivery: UE ZIP from prepared meshes"}});
    ToolDescriptor run;
    run.id="unreal.run_ue";run.module="unreal";run.title="Run UE Workflow";
    run.description="Runs the UE workflow in the open Unreal project and waits for it; output goes to <pack>/!Unreal/FinalProject."+settingsNote;
    run.inputSchema={{"type","object"},{"properties",runProperties},{"required",QJsonArray{"pack_root"}}};
    run.pathArguments={"pack_root"};
    run.writesFiles=true;run.requiresConfirmation=true;
    registry.registerTool(run,runUeTool);

    ToolDescriptor uefn;
    uefn.id="unreal.run_uefn";uefn.module="unreal";uefn.title="Export UEFN Source";
    uefn.description="Imports the pack into the dedicated UEFN project (opening UEFN if needed), builds and validates the demo map and packages the UEFN Source ZIP + ProjectInfoUEFN."+settingsNote;
    uefn.inputSchema={{"type","object"},{"properties",pack},{"required",QJsonArray{"pack_root"}}};
    uefn.pathArguments={"pack_root"};
    uefn.writesFiles=true;uefn.requiresConfirmation=true;
    registry.registerTool(uefn,runUefnTool);

    ToolDescriptor exports;
    exports.id="unreal.list_exports";exports.module="unreal";exports.title="Unreal Exports";
    exports.description="Lists the pack's !Unreal/FinalProject exports (Unreal and UEFN) with ZIPs, renders and ProjectInfo files. Read-only, local.";
    exports.inputSchema={{"type","object"},{"properties",pack},{"required",QJsonArray{"pack_root"}}};
    exports.pathArguments={"pack_root"};
    registry.registerTool(exports,exportsTool);

    ToolDescriptor fortniteStatus;
    fortniteStatus.id="unreal.fortnite_status";fortniteStatus.module="unreal";fortniteStatus.title="Fortnite Session Status";
    fortniteStatus.description="Reads the UEFN play-in-client session and match state and the project open in UEFN (port 8001). Read-only.";
    fortniteStatus.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    registry.registerTool(fortniteStatus,fortniteStatusTool);

    ToolDescriptor session;
    session.id="unreal.fortnite_session";session.module="unreal";session.title="Fortnite Play-Test Session";
    session.description="start: uploads the pack's open UEFN project (it must be the configured one) to a private play-in-client session, waits for "
                        "Connected, starts the match and waits for Running, then reads client log errors. push: re-sends changed content. "
                        "stop: ends the match and the session. Nothing is published.";
    session.inputSchema={{"type","object"},{"properties",QJsonObject{
        {"action",QJsonObject{{"type","string"},{"enum",QJsonArray{"start","push","stop"}}}},
        {"start_game",QJsonObject{{"type","boolean"},{"description","Start the match after connecting (default true)"}}}}}};
    session.requiresConfirmation=true;
    registry.registerTool(session,fortniteSessionTool);

    ToolDescriptor window;
    window.id="unreal.open_window";window.module="unreal";window.title="Open Pipeline Window in Unreal";
    window.description="Shows the Asset Pack Pipeline window inside Unreal Editor.";
    window.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    registry.registerTool(window,openWindowTool);
}
}
