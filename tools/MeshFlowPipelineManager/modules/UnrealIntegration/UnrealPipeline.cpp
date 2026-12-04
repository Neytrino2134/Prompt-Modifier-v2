#include "UnrealPipeline.h"
#include "core/ToolRegistry.h"
#include "modules/PackageBuilder/PackageTypes.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QMap>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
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

QString defaultHubProject() {
    const QString env=qEnvironmentVariable("MESHFLOW_UEFN_PROJECT").trimmed();
    return env.isEmpty()?QStringLiteral("D:/Documents/Fortnite Projects/MeshFlow_AssetPack/MeshFlow_AssetPack.uefnproject"):QDir::fromNativeSeparators(env);
}

QStringList hubPackFolders(const QString& projectFile,QStringList* other) {
    static const QStringList keep{"Collections","Developers","__ExternalActors__","__ExternalObjects__"};
    QStringList packs;
    if(other)other->clear();
    if(projectFile.isEmpty())return packs;
    for(const auto& f:QDir(QFileInfo(projectFile).absolutePath()+"/Content").entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)) {
        if(keep.contains(f.fileName()))continue;
        if(f.fileName().startsWith(QLatin1String("Pack_")))packs<<f.fileName();
        else if(other)*other<<f.fileName();
    }
    return packs;
}

UnrealConfig UnrealConfig::load() {
    UnrealConfig c;
    QSettings s;
    s.beginGroup(QStringLiteral("unreal"));
    // "ue_port_58": the Fab delivery host moved to UE 5.8 on 8008; the old "ue_port" (5.9, 8000) is not carried over.
    c.uePort=s.value("ue_port_58",c.uePort).toInt();
    c.uefnPort=s.value("uefn_port",c.uefnPort).toInt();
    c.uefnProject=QDir::fromNativeSeparators(s.value("uefn_project").toString().trimmed());
    if(c.uefnProject.isEmpty())c.uefnProject=defaultHubProject();
    c.format=s.value("format",c.format).toString();
    c.variants=s.value("variants",c.variants).toString();
    c.images=listSetting(s,"images",c.images);
    c.lod=s.value("lod",c.lod).toInt();
    c.viewModes=listSetting(s,"view_modes",c.viewModes);
    c.diagnosticTargets=listSetting(s,"diagnostic_targets",c.diagnosticTargets);
    c.finalize=s.value("finalize",c.finalize).toBool();
    c.smartNormals=s.value("smart_normals",c.smartNormals).toBool();
    c.video=s.value("video",c.video).toBool();
    c.videoVariants=listSetting(s,"video_variants",c.videoVariants);
    c.videoAspect=s.value("video_aspect",c.videoAspect).toString();
    c.videoResolution=s.value("video_resolution",c.videoResolution).toString();
    c.videoFps=qBound(12,s.value("video_fps",c.videoFps).toInt(),60);
    c.videoSeconds=qBound(2,s.value("video_seconds",c.videoSeconds).toInt(),30);
    c.videoDirection=s.value("video_direction",c.videoDirection).toString();
    c.ffmpeg=QDir::fromNativeSeparators(s.value("ffmpeg").toString().trimmed());
    if(c.uePort<1 || c.uePort>65535)c.uePort=8008;
    if(c.uefnPort<1 || c.uefnPort>65535)c.uefnPort=8001;
    return c;
}
void UnrealConfig::save() const {
    QSettings s;
    s.beginGroup(QStringLiteral("unreal"));
    s.setValue("ue_port_58",uePort);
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
    s.setValue("video",video);
    s.setValue("video_variants",videoVariants.isEmpty()?QStringList{QString()}:videoVariants);
    s.setValue("video_aspect",videoAspect);
    s.setValue("video_resolution",videoResolution);
    s.setValue("video_fps",videoFps);
    s.setValue("video_seconds",videoSeconds);
    s.setValue("video_direction",videoDirection);
    s.setValue("ffmpeg",ffmpeg);
}
QString UnrealConfig::resolvedFfmpeg() const {
    if(!ffmpeg.isEmpty() && QFileInfo(ffmpeg).isFile())return ffmpeg;
    if(const QString onPath=QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));!onPath.isEmpty())return QDir::fromNativeSeparators(onPath);
    for(const auto* known:{"C:/pinokio/bin/miniforge/Library/bin/ffmpeg.exe",
                           "C:/Program Files/MeshFlow Motion/resources/app/node_modules/@remotion/compositor-win32-x64-msvc/ffmpeg.exe",
                           "C:/ffmpeg/bin/ffmpeg.exe"})
        if(QFileInfo(QLatin1String(known)).isFile())return QLatin1String(known);
    return {};
}
QJsonObject UnrealConfig::videoOptions() const {
    return {{"variants",QJsonArray::fromStringList(videoVariants)},{"aspect",videoAspect},{"resolution",videoResolution},
            {"fps",videoFps},{"seconds",videoSeconds},{"direction",videoDirection},{"ffmpeg",QDir::toNativeSeparators(resolvedFfmpeg())}};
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

ToolProgress workflowProgress(const QJsonObject& status) {
    ToolProgress p;
    const auto record=status.value("progress").toObject();
    if(record.isEmpty())return p;
    p.overall=qBound(0.0,record.value("percent").toDouble()/100.0,1.0);
    const auto counted=[](const QJsonObject& o){
        return o.value("total").toInt()>0?QStringLiteral("%1/%2 %3").arg(o.value("done").toInt()).arg(o.value("total").toInt()).arg(o.value("unit").toString()):QString();
    };
    if(record.contains("step")) {
        p.current=QStringLiteral("Step %1/%2 · %3").arg(record.value("step").toInt()).arg(record.value("steps").toInt()).arg(record.value("title").toString());
        if(const QString count=counted(record);!count.isEmpty())p.current+=QStringLiteral(" · ")+count;
    }
    QStringList lines;
    for(const auto& value:record.value("phases").toArray()) {
        const auto phase=value.toObject();
        const QString state=phase.value("status").toString();
        const QString mark=state=="done"?QStringLiteral("✓"):state=="warning"?QStringLiteral("⚠"):state=="running"?QStringLiteral("▶")
                          :state=="failed"?QStringLiteral("✗"):QStringLiteral("·");
        QString line=mark+QStringLiteral("  ")+phase.value("title").toString();
        if(const QString count=counted(phase);!count.isEmpty())line+=QStringLiteral("  ")+count;
        lines<<line;
    }
    p.tasks=lines.join('\n');
    return p;
}

QStringList workflowWarnings(const QJsonObject& status) {
    auto list=status.value("warnings").toArray();
    if(list.isEmpty())list=status.value("result").toObject().value("warnings").toArray();
    QStringList warnings;
    for(const auto& value:std::as_const(list))if(!value.toString().isEmpty())warnings<<value.toString();
    return warnings;
}

QJsonObject textureStatus(const QString& packRoot) {
    const QString unreal=clean(packRoot)+"/!Unreal";
    QFile catalog(unreal+"/MeshInfo.json");
    QJsonObject data;
    if(clean(packRoot).isEmpty() || !catalog.open(QIODevice::ReadOnly))return data;
    data.insert("mesh_info",QDir::toNativeSeparators(catalog.fileName()));
    // asset -> the maps found: "BaseColor", "DirectX", "OpenGL", "ORM", "EmissionStrength".
    QMap<QString,QSet<QString>> found;
    QSet<QString> listedRoles;   // asset|role entries MeshInfo names, readable or not
    const auto convention=[](const QString& label,const QString& path) {
        const QString text=label.toLower(),stem=QFileInfo(path).completeBaseName().toLower();
        if(text=="directx" || text=="dx" || (text.isEmpty() && (stem.endsWith("_directx") || stem.endsWith("_dx"))))return QStringLiteral("DirectX");
        return QStringLiteral("OpenGL"); // unlabeled normals are Blender/OpenGL bakes
    };
    for(const auto& value:QJsonDocument::fromJson(catalog.readAll()).object().value("meshes").toArray()) {
        const auto mesh=value.toObject();
        const QString asset=mesh.value("asset").toString();
        if(asset.isEmpty())continue;
        auto& maps=found[asset];
        for(const auto& entry:mesh.value("textures").toArray()) {
            const auto texture=entry.toObject();
            const QString role=texture.value("role").toString(),path=texture.value("path").toString();
            if(path.isEmpty() || (role!="BaseColor" && role!="Normal" && role!="ORM" && role!="EmissionStrength"))continue;
            listedRoles.insert(asset+'|'+role);
            if(!QFileInfo(QDir(unreal).absoluteFilePath(path)).isFile())continue;
            maps.insert(role=="Normal"?convention(texture.value("convention").toString(),path):role);
        }
    }
    const QString folder=unreal+"/FBX/Textures/";
    QSet<QString> known;
    QJsonArray assets;
    QHash<QString,int> totals;
    for(auto it=found.begin();it!=found.end();++it) {
        const QString asset=it.key(),stem=folder+"T_"+asset+'_';
        auto& maps=it.value();
        for(const auto& role:{QStringLiteral("BaseColor"),QStringLiteral("ORM"),QStringLiteral("EmissionStrength")})
            if(!listedRoles.contains(asset+'|'+role) && QFileInfo(stem+role+".png").isFile())maps.insert(role);
        if(!listedRoles.contains(asset+"|Normal"))
            for(const auto& suffix:{"Normal_DirectX","Normal_DX","Normal_OpenGL","Normal_GL","Normal"})
                if(QFileInfo(stem+suffix+".png").isFile())maps.insert(convention({},stem+suffix+".png"));
        const bool dx=maps.contains("DirectX"),gl=maps.contains("OpenGL");
        const QJsonObject row{{"asset",asset},{"base_color",maps.contains("BaseColor")},{"normal_dx",dx},{"normal_gl",gl},
                              {"orm",maps.contains("ORM")},{"emission",maps.contains("EmissionStrength")}};
        assets.append(row);
        for(const auto& key:{"base_color","normal_dx","normal_gl","orm","emission"})totals[key]+=row.value(key).toBool()?1:0;
        totals["normal"]+=(dx||gl)?1:0;
        known.insert(asset);
    }
    // Files left by an earlier export under other asset names.
    static const QRegularExpression named(QStringLiteral(R"(^T_(.+)_(?:BaseColor|Normal(?:_[A-Za-z]+)?|ORM|EmissionStrength)\.png$)"));
    int other=0;
    for(const auto& file:QDir(folder).entryList({"T_*.png"},QDir::Files)) {
        const auto m=named.match(file);
        if(m.hasMatch() && !known.contains(m.captured(1)))++other;
    }
    QJsonObject counts{{"assets",int(assets.size())}};
    for(const auto& key:{"base_color","normal","normal_dx","normal_gl","orm","emission"})counts.insert(key,totals.value(key));
    data.insert("assets",assets);
    data.insert("totals",counts);
    data.insert("other_files",other);
    return data;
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
            bool projectArchive=false;
            for(const auto& zip:zips) {
                const auto name=zip.toString();
                if(kind=="UEFN"?name.endsWith("_UEFN_Source.zip",Qt::CaseInsensitive):
                   name.contains("_Project",Qt::CaseInsensitive))projectArchive=true;
            }
            if(projectArchive && !infos.isEmpty() && row.value("stamp").toString()>latest.value(kind).toObject().value("stamp").toString())latest.insert(kind,row);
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
        *error=QStringLiteral("Unreal Editor is not reachable over MCP (%1). Open the UE 5.8 project FAB_Projects_5_8 with Asset Pack Pipeline, Unreal MCP and "
                              "Toolset Registry enabled; if MCP does not start by itself, run ModelContextProtocol.StartServer %2 in its console.").arg(*error).arg(client.port());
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
    if(uefnPlan && config.uefnProject.isEmpty())return ToolResult::failure(QStringLiteral("Choose the UEFN hub .uefnproject first."));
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
        const QString state=status.value("status").toString();
        ToolProgress p=workflowProgress(status);
        if(p.current.isEmpty()) {   // an older plugin names only the stage
            p.current=stage;
            p.overall=steps.isEmpty()?0:double(qMax(0,stageIndex-1))/double(steps.size());
        }
        p.overall=qMin(0.99,p.overall);
        context.progress(p);
        if(!isFinished(state))continue;
        record.insert("job_id",jobId);
        if(state==QLatin1String("passed")) {
            const QStringList warnings=workflowWarnings(status);
            for(const auto& warning:warnings)context.warning(warning);
            if(!warnings.isEmpty()) {
                context.warning(QStringLiteral("Finished with %1 warning(s).").arg(warnings.size()));
                record.insert("warnings",QJsonArray::fromStringList(warnings));
            }
            return ToolResult::success(record);
        }
        if(state==QLatin1String("cancelled"))return ToolResult::cancel(record);
        QString message=status.value("error").toString();
        if(state==QLatin1String("partial"))message=QStringLiteral("Partial result: %1").arg(message.isEmpty()?QStringLiteral("some files were saved, see the report"):message);
        return ToolResult::failure(message.isEmpty()?QStringLiteral("Workflow ended as %1.").arg(state):message,record);
    }
}

// Video · Turntable 360°: the plugin's start_turntables for the profiles of a finished UE job, MP4s
// next to its ZIP (or in the plugin's animation folder), followed with get_job_status to the end.
ToolResult runTurntables(McpClient& ue,const UnrealConfig& config,const QJsonObject& job,ToolContext& context) {
    const auto profiles=job.value("profile_paths").toObject();
    QJsonArray paths;
    for(const auto& variant:config.videoVariants) {
        const QString key=variant==QLatin1String("MID")?QStringLiteral("Nanite"):QStringLiteral("LOD");
        if(profiles.contains(key))paths.append(profiles.value(key).toString());
    }
    if(paths.isEmpty())return ToolResult::failure(QStringLiteral("Video: the UE job has no %1 profile.").arg(config.videoVariants.join(QStringLiteral(" / "))));
    const QString ffmpeg=config.resolvedFfmpeg();
    if(ffmpeg.isEmpty())return ToolResult::failure(QStringLiteral("Video: no ffmpeg.exe with libx264 found; set it in Unreal Integration → Video."));
    const QString zip=job.value("result").toObject().value("zip_path").toString();
    QJsonObject args{{"profile_paths",QString::fromUtf8(QJsonDocument(paths).toJson(QJsonDocument::Compact))},
                     {"aspect",config.videoAspect},{"resolution",config.videoResolution},{"ffmpeg",QDir::toNativeSeparators(ffmpeg)},
                     {"direction",config.videoDirection},{"fps",config.videoFps},{"seconds",config.videoSeconds}};
    if(!zip.isEmpty())args.insert("delivery_directory",QFileInfo(zip).absolutePath());
    context.info(QStringLiteral("Video · Turntable 360°: %1, %2 %3, %4 fps, %5 s, %6").arg(config.videoVariants.join(QStringLiteral(" + ")),config.videoAspect,
                     config.videoResolution).arg(config.videoFps).arg(config.videoSeconds).arg(config.videoDirection));
    QString error;
    const auto started=ue.pipeline(QStringLiteral("start_turntables"),args,120000,&error);
    if(!error.isEmpty())return ToolResult::failure(QStringLiteral("Video: %1").arg(error),{{"video_options",config.videoOptions()}});
    const QString runId=started.isString()?started.toString():started.toObject().value("run_id").toString();
    if(runId.isEmpty())return ToolResult::failure(QStringLiteral("Video: the plugin did not start the turntable."));
    context.info(QStringLiteral("Turntable run %1").arg(runId));
    QJsonObject report;
    QElapsedTimer sinceAnswer;sinceAnswer.start();
    bool cancelSent=false;
    while(true) {
        if(context.isCancelled() && !cancelSent) {
            QString e;ue.pipeline(QStringLiteral("cancel_job"),{{"run_id",runId}},30000,&e);
            context.warning(QStringLiteral("Video cancel requested; Unreal stops after the current clip."));
            cancelSent=true;
        }
        QThread::msleep(3000);
        QString e;
        const auto value=ue.pipeline(QStringLiteral("get_job_status"),{{"run_id",runId}},20000,&e);
        if(!e.isEmpty()) {
            if(sinceAnswer.elapsed()>15*60*1000)return ToolResult::failure(QStringLiteral("Video: Unreal has not answered for 15 min (%1).").arg(e),report);
            continue;
        }
        sinceAnswer.restart();
        report=value.isString()?QJsonDocument::fromJson(value.toString().toUtf8()).object():value.toObject();
        const auto rows=report.value("assets").toArray();
        int done=0;QString current;
        for(const auto& row:rows) {
            const QString st=row.toObject().value("status").toString();
            if(st==QLatin1String("passed") || st==QLatin1String("failed") || st==QLatin1String("cancelled"))++done;
            else if(st==QLatin1String("running"))current=row.toObject().value("id").toString();
        }
        ToolProgress p;
        p.overall=rows.isEmpty()?0:qMin(0.99,double(done)/rows.size());
        p.current=QStringLiteral("Video %1/%2%3").arg(done).arg(rows.size()).arg(current.isEmpty()?QString():QStringLiteral(" · ")+current);
        p.filesDone=done;p.filesTotal=rows.size();
        context.progress(p);
        const QString status=report.value("status").toString();
        if(status==QLatin1String("running"))continue;
        QJsonArray videos;int failed=0;
        for(const auto& row:rows) {
            const auto o=row.toObject();
            if(o.value("status").toString()==QLatin1String("passed"))videos.append(o.value("output_path"));
            else ++failed;
        }
        QJsonObject data{{"run_id",runId},{"status",status},{"videos",videos},{"output_directory",report.value("output_directory")},{"video_options",config.videoOptions()}};
        context.info(QStringLiteral("Video: %1 MP4 in %2").arg(videos.size()).arg(QDir::toNativeSeparators(report.value("output_directory").toString())));
        if(status==QLatin1String("cancelled"))return ToolResult::cancel(data);
        if(status!=QLatin1String("passed") || failed)
            return ToolResult::failure(QStringLiteral("Video: %1 (%2 of %3 clips failed).").arg(report.value("error").toString(status)).arg(failed).arg(rows.size()),data);
        return ToolResult::success(data);
    }
}

ToolResult runUeTool(const QJsonObject& args,ToolContext& context) {
    auto config=UnrealConfig::load();
    if(args.contains("video"))config.video=args.value("video").toBool();
    const QString pack=args.value("pack_root").toString();
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    const QString operation=args.value("operation").toString(QStringLiteral("prepare"));
    if(!QStringList{"prepare","render","delivery"}.contains(operation))return ToolResult::failure(QStringLiteral("operation must be prepare, render or delivery"));
    McpClient ue(config.uePort);
    QString error;
    if(!connectUe(ue,context,&error))return ToolResult::failure(error);
    auto result=runWorkflow(ue,QStringLiteral("start_ue_workflow"),config.ueOptions(pack,operation),true,context);
    if(result.ok)QSettings().setValue(QStringLiteral("unreal/last_ue_job/%1").arg(QFileInfo(pack).fileName()),result.data.value("job_id").toString());
    // Video after a passed prepare/render (the meshes are still imported in the host project).
    if(result.ok && config.video && operation!=QLatin1String("delivery") && !context.isCancelled()) {
        const auto video=runTurntables(ue,config,result.data,context);
        result.data.insert("video",video.ok?video.data:QJsonObject{{"error",video.error},{"data",video.data}});
        if(!video.ok)context.warning(video.error.isEmpty()?QStringLiteral("Video was not rendered."):video.error);
    }
    result.data.insert("exports",inspectExports(pack));
    return result;
}

// Renders the turntable videos of the pack's last UE job (or job_id) without running the workflow again.
ToolResult renderVideoTool(const QJsonObject& args,ToolContext& context) {
    const auto config=UnrealConfig::load();
    const QString pack=args.value("pack_root").toString();
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    const QString jobId=args.value("job_id").toString(QSettings().value(QStringLiteral("unreal/last_ue_job/%1").arg(QFileInfo(pack).fileName())).toString());
    if(jobId.isEmpty())return ToolResult::failure(QStringLiteral("No UE job of %1 known yet: run the UE workflow first or pass job_id.").arg(QFileInfo(pack).fileName()));
    McpClient ue(config.uePort);
    QString error;
    if(!connectUe(ue,context,&error))return ToolResult::failure(error);
    const auto job=ue.pipeline(QStringLiteral("workflow_status"),{{"job_id",jobId}},20000,&error).toObject();
    if(!error.isEmpty())return ToolResult::failure(error);
    if(job.value("status").toString()!=QLatin1String("passed"))return ToolResult::failure(QStringLiteral("UE job %1 is %2, not passed.").arg(jobId,job.value("status").toString()));
    return runTurntables(ue,config,job,context);
}

ToolResult clearHub(const UnrealConfig& config,ToolContext& context);
bool connectUefn(McpClient& uefn,int port,QString* error);
QJsonObject openUefnProject(McpClient& uefn,QString* error);

ToolResult runUefnTool(const QJsonObject& args,ToolContext& context) {
    auto config=UnrealConfig::load();
    if(args.contains("format"))config.format=args.value("format").toString().toUpper();
    if(config.format!="FBX" && config.format!="GLB")return ToolResult::failure("format must be FBX or GLB");
    // Agent jobs can name the live hub without changing the user's saved UI selection.
    if(args.contains("uefn_project"))config.uefnProject=clean(args.value("uefn_project").toString());
    const QString pack=args.value("pack_root").toString();
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    if(config.uefnProject.isEmpty() || !QFileInfo(config.uefnProject).isFile())
        return ToolResult::failure(QStringLiteral("UEFN hub project not found: %1. Choose its .uefnproject in Quick Start.")
                                       .arg(config.uefnProject.isEmpty()?QStringLiteral("not set"):QDir::toNativeSeparators(config.uefnProject)));
    McpClient ue(config.uePort);
    QString error;
    if(!connectUe(ue,context,&error))return ToolResult::failure(error);
    // The export runs in the UEFN already open with the hub. Without that check the exporter
    // starts a second UEFN on the configured port, which stops at Recent Projects.
    {
        McpClient uefn(config.uefnPort);
        if(!connectUefn(uefn,config.uefnPort,&error))
            return ToolResult::failure(QStringLiteral("%1 Check the UEFN port in Unreal Integration (UEFN's MCP default is 8001); "
                                                      "MeshFlow does not start a second UEFN.").arg(error));
        const auto open=openUefnProject(uefn,&error);
        if(!error.isEmpty())return ToolResult::failure(error);
        const QString openFile=open.value("file").toString();
        if(openFile.isEmpty() || QFileInfo(openFile).absoluteFilePath().compare(QFileInfo(config.uefnProject).absoluteFilePath(),Qt::CaseInsensitive)!=0)
            return ToolResult::failure(QStringLiteral("UEFN on port %1 has %2 open, not the hub %3. Open the hub project in that UEFN, then retry.")
                                           .arg(config.uefnPort)
                                           .arg(openFile.isEmpty()?QStringLiteral("no project (Recent Projects)"):QDir::toNativeSeparators(openFile),
                                                QDir::toNativeSeparators(config.uefnProject)));
        context.info(QStringLiteral("UEFN on port %1 has the hub open: %2").arg(config.uefnPort).arg(QDir::toNativeSeparators(openFile)));
    }
    // The hub is re-used: the previous pack goes first (backup, folders, demo actors).
    const auto cleared=clearHub(config,context);
    if(!cleared.ok || cleared.cancelled)return cleared;
    context.info(QStringLiteral("UEFN Source into %1; the exporter starts UEFN if port %2 is closed and waits for the project's map.")
                     .arg(QDir::toNativeSeparators(config.uefnProject)).arg(config.uefnPort));
    if(context.isCancelled())return ToolResult::cancel();
    // UEFN exports run in a separate process and have no cancel command.
    auto result=runWorkflow(ue,QStringLiteral("start_uefn_export"),config.uefnOptions(pack),false,context);
    result.data.insert("hub",cleared.data);
    result.data.insert("exports",inspectExports(pack));
    return result;
}

ToolResult clearHubTool(const QJsonObject&,ToolContext& context) {
    const auto config=UnrealConfig::load();
    if(config.uefnProject.isEmpty() || !QFileInfo(config.uefnProject).isFile())
        return ToolResult::failure(QStringLiteral("UEFN hub project not found: %1").arg(QDir::toNativeSeparators(config.uefnProject)));
    return clearHub(config,context);
}

ToolResult texturesTool(const QJsonObject& args,ToolContext&) {
    const auto status=textureStatus(args.value("pack_root").toString());
    if(status.isEmpty())return ToolResult::failure(QStringLiteral("No !Unreal/MeshInfo.json in the pack."));
    return ToolResult::success(status);
}
ToolResult exportsTool(const QJsonObject& args,ToolContext&) {return ToolResult::success(inspectExports(args.value("pack_root").toString()));}

// --- Fortnite play-test session through UEFN's own SessionToolset (UEFN MCP, port 8001) ---
const QString kSessionToolset=QStringLiteral("ValkyrieFortniteToolset.SessionToolset");
const QString kPythonToolset=QStringLiteral("editor_toolset.toolsets.python_scripting.PythonScriptingTools");

QString sessionCall(McpClient& uefn,const QString& tool,const QJsonObject& args,int timeoutMs,QString* error) {
    const auto value=uefn.callTool(kSessionToolset,tool,args,timeoutMs,error);
    return value.isString()?value.toString():QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
}

// Runs a Python script in UEFN; the script prints one JSON object as its last line.
QJsonObject runUefnPython(McpClient& uefn,const QString& script,int timeoutMs,QString* error) {
    QString e;
    uefn.callTool(kPythonToolset,QStringLiteral("read_me"),{},15000,&e);
    const auto value=uefn.callTool(kPythonToolset,QStringLiteral("execute_python"),
                                   {{"script",QJsonObject{{"language","Python"},{"content",script}}}},timeoutMs,error);
    if(!error->isEmpty())return {};
    QString text=value.isString()?value.toString():QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
    const auto lines=text.split('\n',Qt::SkipEmptyParts);
    for(auto it=lines.crbegin();it!=lines.crend();++it) {
        const auto doc=QJsonDocument::fromJson(it->trimmed().toUtf8());
        if(doc.isObject())return doc.object();
    }
    if(value.isObject() && !value.toObject().isEmpty())return value.toObject();
    *error=QStringLiteral("no JSON result: %1").arg(text.left(300));
    return {};
}

// The project and map open in UEFN, read through its Python scripting tool.
QJsonObject openUefnProject(McpClient& uefn,QString* error) {
    static const QString probe=QStringLiteral(
        "import json\nlibrary = getattr(unreal, 'ValkyrieProjectLibrary', None)\n"
        "handle = library.get_main_project() if library else None\n"
        "world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()\n"
        "print(json.dumps({'file': library.get_project_file_name(handle) if library and library.is_project_handle_valid(handle) else '', "
        "'world': world.get_path_name() if world else ''}))\n");
    const auto result=runUefnPython(uefn,probe,30000,error);
    if(!error->isEmpty())*error=QStringLiteral("Could not read the open UEFN project: %1").arg(*error);
    return result;
}

bool connectUefn(McpClient& uefn,int port,QString* error) {
    if(uefn.initialize(error,5000))return true;
    *error=QStringLiteral("UEFN is not reachable over MCP on port %1 (%2). Open the pack's UEFN project and type "
                          "ModelContextProtocol.StartServer %1 in the UEFN console.").arg(port).arg(*error);
    return false;
}

// Removes the previous pack from the UEFN hub. Runs in UEFN (it must have the hub and its map open):
// demo actors (tag MESHFLOW.UEFNDemo or a mesh from a removed folder) are destroyed and the map saved,
// then each Content/Pack_* folder is deleted through the editor. Template content stays.
const char* kClearHubScript=R"PY(import json, os, unreal
from pathlib import Path
PROJECT = %1[0]
DRY = %2
KEEP = {'Collections', 'Developers', '__ExternalActors__', '__ExternalObjects__'}
library = getattr(unreal, 'ValkyrieProjectLibrary', None)
if library is None:
    raise RuntimeError('This MCP port belongs to Unreal Editor rather than UEFN')
handle = library.get_main_project()
active = library.get_project_file_name(handle) if library.is_project_handle_valid(handle) else ''
if not active or os.path.normcase(os.path.abspath(active)) != os.path.normcase(os.path.abspath(PROJECT)):
    raise RuntimeError('UEFN has ' + (active or 'no project') + ' open, not the hub ' + PROJECT)
descriptor = json.loads(Path(PROJECT).read_text(encoding='utf-8-sig'))
mount = '/' + [p['name'] for p in descriptor.get('plugins', []) if p.get('bIsRoot')][0]
content = Path(PROJECT).parent / 'Content'
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
world_path = world.get_path_name() if world else ''
if not world_path.startswith(mount + '/'):
    raise RuntimeError('Open the hub map in UEFN first (open world: ' + (world_path or 'none') + ')')
folders = sorted(p.name for p in content.iterdir() if p.is_dir() and p.name not in KEEP)
packs = [f for f in folders if f.startswith('Pack_')]
other = [f for f in folders if not f.startswith('Pack_')]
prefixes = tuple(mount + '/' + f + '/' for f in packs)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
def is_demo(actor):
    if 'MESHFLOW.UEFNDemo' in [str(t) for t in actor.tags]:
        return True
    component = getattr(actor, 'static_mesh_component', None)
    mesh = component.static_mesh if component else None
    return bool(prefixes and mesh and mesh.get_path_name().startswith(prefixes))
demo = [a for a in actors.get_all_level_actors() if is_demo(a)]
result = {'mount': mount, 'map': world_path, 'packs': packs, 'other': other, 'demo_actors': len(demo)}
if not DRY:
    if other:
        raise RuntimeError('The hub holds folders MeshFlow does not remove: ' + ', '.join(other))
    for actor in demo:
        actors.destroy_actor(actor)
    if demo and not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level():
        raise RuntimeError('Could not save the hub map after removing the demo actors')
    for folder in packs:
        if unreal.EditorAssetLibrary.does_directory_exist(mount + '/' + folder):
            unreal.EditorAssetLibrary.delete_directory(mount + '/' + folder)
    for folder in packs:
        path = content / folder
        if path.is_dir() and not any(p.is_file() for p in path.rglob('*')):
            for sub in sorted((p for p in path.rglob('*') if p.is_dir()), key=lambda p: len(p.parts), reverse=True):
                sub.rmdir()
            path.rmdir()
    result['remaining'] = [f for f in packs if (content / f).is_dir()]
    result['demo_left'] = sum(1 for a in actors.get_all_level_actors() if is_demo(a))
    result['dirty_maps'] = [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()]
print(json.dumps(result))
)PY";

// Copies the hub's source files (no Saved/Intermediate/DerivedDataCache/.lore) to a stamped backup folder.
bool backupHub(const QString& projectFile,QString* backupDir,qint64* bytes,QString* error) {
    const QDir root(QFileInfo(projectFile).absolutePath());
    const QString stamp=QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
    QDir base(root.absolutePath());
    base.cdUp();base.cdUp();   // D:/Documents
    *backupDir=QDir::cleanPath(base.absolutePath()+QStringLiteral("/MeshFlow/UEFNHubBackups/%1_%2").arg(root.dirName(),stamp));
    *bytes=0;
    static const QStringList skip{"Saved","Intermediate","DerivedDataCache",".lore"};
    QDirIterator it(root.absolutePath(),QDir::Files|QDir::Hidden|QDir::NoDotAndDotDot,QDirIterator::Subdirectories);
    while(it.hasNext()) {
        const QString file=it.next();
        const QString rel=root.relativeFilePath(file);
        if(skip.contains(rel.section('/',0,0)))continue;
        const QString target=*backupDir+"/"+rel;
        if(!QDir().mkpath(QFileInfo(target).absolutePath()) || !QFile::copy(file,target)) {
            *error=QStringLiteral("Could not back up %1 to %2").arg(QDir::toNativeSeparators(file),QDir::toNativeSeparators(target));
            return false;
        }
        *bytes+=QFileInfo(file).size();
    }
    return true;
}

ToolResult clearHub(const UnrealConfig& config,ToolContext& context) {
    QStringList other;
    const QStringList packs=hubPackFolders(config.uefnProject,&other);
    QJsonObject data{{"project",QDir::toNativeSeparators(config.uefnProject)},{"packs",QJsonArray::fromStringList(packs)},{"other",QJsonArray::fromStringList(other)}};
    if(!other.isEmpty())
        return ToolResult::failure(QStringLiteral("The UEFN hub holds folders that are not MeshFlow packs: %1. Remove or move them in UEFN first.").arg(other.join(", ")),data);
    if(packs.isEmpty()) {context.info(QStringLiteral("UEFN hub is clear (no Pack_* folders)."));data.insert("cleared",false);return ToolResult::success(data);}
    context.info(QStringLiteral("UEFN hub holds %1; removing it before the export.").arg(packs.join(", ")));
    McpClient uefn(config.uefnPort);
    QString error;
    if(!uefn.initialize(&error,5000))
        return ToolResult::failure(QStringLiteral("Open the UEFN hub %1 with its map (UEFN MCP on port %2 does not answer: %3), then retry.")
                                       .arg(QDir::toNativeSeparators(config.uefnProject)).arg(config.uefnPort).arg(error),data);
    const QString project=QString::fromUtf8(QJsonDocument(QJsonArray{QDir::fromNativeSeparators(config.uefnProject)}).toJson(QJsonDocument::Compact));
    const auto plan=runUefnPython(uefn,QString::fromLatin1(kClearHubScript).arg(project,QStringLiteral("True")),60000,&error);
    if(!error.isEmpty())return ToolResult::failure(QStringLiteral("UEFN hub check failed: %1").arg(error),data);
    context.info(QStringLiteral("Hub map %1: %2 demo actor(s) to remove.").arg(plan.value("map").toString()).arg(plan.value("demo_actors").toInt()));
    if(context.isCancelled())return ToolResult::cancel(data);
    QString backup;
    qint64 bytes=0;
    ToolProgress step;
    step.current=QStringLiteral("Backing up the UEFN hub");
    context.progress(step);
    if(!backupHub(config.uefnProject,&backup,&bytes,&error))return ToolResult::failure(error,data);
    data.insert("backup",QDir::toNativeSeparators(backup));
    context.info(QStringLiteral("Hub backup: %1 (%2 MB)").arg(QDir::toNativeSeparators(backup)).arg(bytes/1048576));
    if(context.isCancelled())return ToolResult::cancel(data);
    step.current=QStringLiteral("Removing the previous pack from the UEFN hub");
    context.progress(step);
    const auto done=runUefnPython(uefn,QString::fromLatin1(kClearHubScript).arg(project,QStringLiteral("False")),600000,&error);
    // A timeout is not proof of failure: the disk tells what is left.
    const QStringList left=hubPackFolders(config.uefnProject);
    data.insert("result",done);
    data.insert("remaining",QJsonArray::fromStringList(left));
    if(!left.isEmpty())
        return ToolResult::failure(QStringLiteral("The UEFN hub still holds %1%2. The backup is in %3.").arg(left.join(", "),
            error.isEmpty()?QString():QStringLiteral(" (%1)").arg(error),QDir::toNativeSeparators(backup)),data);
    if(!error.isEmpty())context.warning(QStringLiteral("UEFN did not answer the cleanup (%1), but the pack folders are gone.").arg(error));
    if(done.value("demo_left").toInt()>0)return ToolResult::failure(QStringLiteral("%1 demo actor(s) are still on the hub map.").arg(done.value("demo_left").toInt()),data);
    if(!done.value("dirty_maps").toArray().isEmpty())context.warning(QStringLiteral("The hub map has unsaved changes; the export saves it again."));
    context.info(QStringLiteral("UEFN hub cleared: %1 folder(s), %2 demo actor(s).").arg(packs.size()).arg(done.value("demo_actors").toInt()));
    data.insert("cleared",true);
    return ToolResult::success(data);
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
    ready.description="Checks Unreal MCP (UE 5.8, port 8008), the MESHFLOW Asset Pack Pipeline toolset, the active job and whether UEFN MCP (port 8001) answers. Read-only.";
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
    runProperties.insert("video",QJsonObject{{"type","boolean"},{"description","Render the Turntable 360° MP4s after a passed prepare/render (default: the Video setting, on)"}});
    ToolDescriptor run;
    run.id="unreal.run_ue";run.module="unreal";run.title="Run UE Workflow";
    run.description="Runs the UE workflow in the open Unreal project and waits for it; output goes to <pack>/!Unreal/FinalProject. "
                    "Then, with Video on (default), renders one Turntable 360° MP4 per model and variant next to the ZIP."+settingsNote;
    run.inputSchema={{"type","object"},{"properties",runProperties},{"required",QJsonArray{"pack_root"}}};
    run.pathArguments={"pack_root"};
    run.writesFiles=true;run.requiresConfirmation=true;
    registry.registerTool(run,runUeTool);

    auto videoProperties=pack;
    videoProperties.insert("job_id",QJsonObject{{"type","string"},{"description","UE workflow job (default: the pack's last passed UE job in MeshFlow)"}});
    ToolDescriptor video;
    video.id="unreal.render_video";video.module="unreal";video.title="Render Turntable Video";
    video.description="Video · Turntable 360°: one MP4 per imported model and selected variant (MID / LOW) of a passed UE job, next to its ZIP. "
                      "Uses the Video settings (aspect, resolution, fps, seconds, direction, ffmpeg)."+settingsNote;
    video.inputSchema={{"type","object"},{"properties",videoProperties},{"required",QJsonArray{"pack_root"}}};
    video.pathArguments={"pack_root"};
    video.writesFiles=true;video.requiresConfirmation=true;
    registry.registerTool(video,renderVideoTool);

    ToolDescriptor uefn;
    uefn.id="unreal.run_uefn";uefn.module="unreal";uefn.title="Export UEFN Source";
    uefn.description="Clears the previous pack from the UEFN hub (backup first), imports the pack into it (opening UEFN if needed), builds and validates the demo map and packages the UEFN Source ZIP + ProjectInfoUEFN."+settingsNote;
    uefn.inputSchema={{"type","object"},{"properties",pack},{"required",QJsonArray{"pack_root"}}};
    auto uefnProperties=pack;
    uefnProperties.insert("uefn_project",stringProperty("Optional explicit UEFN hub .uefnproject; otherwise uses the saved UI setting."));
    uefnProperties.insert("format",QJsonObject{{"type","string"},{"enum",QJsonArray{"FBX","GLB"}},
        {"description","Source format for this job; otherwise uses the saved UI setting."}});
    uefn.inputSchema.insert("properties",uefnProperties);
    uefn.pathArguments={"pack_root"};
    uefn.writesFiles=true;uefn.requiresConfirmation=true;
    registry.registerTool(uefn,runUefnTool);

    ToolDescriptor clear;
    clear.id="unreal.clear_uefn_hub";clear.module="unreal";clear.title="Clear UEFN Hub";
    clear.description="Backs up the UEFN hub project, then removes its Content/Pack_* folders and MeshFlow demo actors through UEFN (port 8001); "
                      "template content stays. UEFN must have the hub and its map open.";
    clear.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    clear.writesFiles=true;clear.requiresConfirmation=true;
    registry.registerTool(clear,clearHubTool);

    ToolDescriptor textures;
    textures.id="unreal.textures";textures.module="unreal";textures.title="Pack Textures";
    textures.description="Which maps each asset has for the Unreal import: BaseColor and Normal (DirectX / OpenGL) are required, "
                         "ORM and EmissionStrength optional. Read-only, local.";
    textures.inputSchema={{"type","object"},{"properties",pack},{"required",QJsonArray{"pack_root"}}};
    textures.pathArguments={"pack_root"};
    registry.registerTool(textures,texturesTool);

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
