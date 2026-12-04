#include "FabPublisher.h"
#include "core/ToolRegistry.h"
#include "ListingEditor.h"
#include "ListingPresets.h"
#include "modules/PackageBuilder/PackageTypes.h"
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QSaveFile>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QProcess>
#include <QProcessEnvironment>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QUrl>

namespace MeshFlow::Market {
namespace {
QString clean(const QString& path) {return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
constexpr int kScanFirst=47821,kScanLast=47830;
constexpr int kStartSeconds=60;   // npm and tsx need a while on a cold start
constexpr int kPanelSeconds=25;   // the side panel reconnects on its own
BridgeLauncher& launcher() {static BridgeLauncher value;return value;}
QMutex& startLock() {static QMutex mutex;return mutex;}
// Waits while the thread keeps serving its events.
void pause(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms,&loop,&QEventLoop::quit);
    loop.exec();
}
}

BridgeConfig BridgeConfig::defaults() {
    BridgeConfig c;
    c.extensionDir=QStringLiteral("D:/Projects/Fab-Publisher-Assistant-Chrome");
    c.port=47821;
    return c;
}
BridgeConfig BridgeConfig::load() {
    const auto d=defaults();
    QSettings s;
    s.beginGroup(QStringLiteral("marketplace"));
    BridgeConfig c;
    const QString dir=s.value(QStringLiteral("extension_dir")).toString().trimmed();
    c.extensionDir=dir.isEmpty()?d.extensionDir:QDir::fromNativeSeparators(dir);
    c.port=s.value(QStringLiteral("bridge_port"),d.port).toInt();
    if(c.port<1 || c.port>65535)c.port=d.port;
    c.token=s.value(QStringLiteral("bridge_token")).toString().trimmed();
    c.autoStart=s.value(QStringLiteral("auto_start_bridge"),true).toBool();
    return c;
}
void BridgeConfig::save() const {
    const auto d=defaults();
    QSettings s;
    s.beginGroup(QStringLiteral("marketplace"));
    s.setValue(QStringLiteral("extension_dir"),QDir::cleanPath(extensionDir)==QDir::cleanPath(d.extensionDir)?QString():extensionDir);
    s.setValue(QStringLiteral("bridge_port"),port);
    s.setValue(QStringLiteral("bridge_token"),token.trimmed());
    s.setValue(QStringLiteral("auto_start_bridge"),autoStart);
}
bool startBridgeProcess(const BridgeConfig& config,bool minimized,QString* error) {
    if(!QFileInfo(QDir(config.extensionDir).filePath(QStringLiteral("bridge/server.ts"))).isFile()) {
        if(error)*error=QStringLiteral("bridge\\server.ts not found in %1. Set the extension folder in Settings → Marketplace.")
                            .arg(QDir::toNativeSeparators(config.extensionDir));
        return false;
    }
    QProcess process;
    process.setProgram(QStringLiteral("cmd.exe"));
#ifdef Q_OS_WIN
    process.setNativeArguments(QStringLiteral("/c start \"FAB Publisher Bridge\" %1cmd /k npm run bridge").arg(minimized?QStringLiteral("/min "):QString()));
#endif
    process.setWorkingDirectory(QDir::toNativeSeparators(config.extensionDir));
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("FPA_BRIDGE_PORT"),QString::number(config.port));
    process.setProcessEnvironment(env);
    if(!process.startDetached()) {
        if(error)*error=QStringLiteral("Could not start cmd.exe for the bridge.");
        return false;
    }
    return true;
}
void setBridgeLauncher(BridgeLauncher value) {launcher()=std::move(value);}
QString BridgeConfig::tokenFile() const {return QDir(extensionDir).filePath(QStringLiteral("bridge/.bridge-token"));}
QString BridgeConfig::resolvedToken() const {
    if(!token.trimmed().isEmpty())return token.trimmed();
    QFile file(tokenFile());
    if(!file.open(QIODevice::ReadOnly))return {};
    return QString::fromUtf8(file.read(4096)).trimmed();
}

const QList<FormatSlot>& formatSlots() {
    static const QList<FormatSlot> list={
        {"Unreal Engine","ProjectInfoUE.json",{"_UE_Project.zip"}},
        {"UEFN Source","ProjectInfoUEFN.json",{"_UEFN_Source.zip"}},
        {"Blender","MeshInfo_BlendFinal.json",{"_Blend_Lowpoly.zip","_Blend_Highpoly.zip"}},
        {"FBX","MeshInfo_FBX.json",{"_FBX.zip"}},
        {"GLB","MeshInfo_GLB.json",{"_GLB.zip"}},
        {"GLTF","MeshInfo_GLTF.json",{"_GLTF.zip"}},
        {"ZBrush","MeshInfo_ZTL.json",{"_ZBrush.zip"}},
    };
    return list;
}
QString outputFolder(const QString& packRoot) {return packRoot.trimmed().isEmpty()?QString():QDir::cleanPath(clean(packRoot)+QStringLiteral("/Output"));}

QJsonObject inspectOutput(const QString& packRoot) {
    QJsonObject data;
    const QString pack=clean(packRoot);
    const QString output=outputFolder(pack);
    data.insert("pack_root",QDir::toNativeSeparators(pack));
    data.insert("output",QDir::toNativeSeparators(output));
    const bool exists=!output.isEmpty() && QFileInfo(output).isDir();
    data.insert("output_exists",exists);
    QStringList zips,jsons;
    QJsonArray archives;
    qint64 zipBytes=0;
    if(exists) {
        for(const auto& info:QDir(output).entryInfoList({"*.zip"},QDir::Files,QDir::Name)) {
            zips<<info.fileName();
            zipBytes+=info.size();
            archives.append(QJsonObject{{"name",info.fileName()},{"bytes",double(info.size())}});
        }
        jsons=QDir(output).entryList({"*.json"},QDir::Files,QDir::Name);
    }
    data.insert("archives",archives);
    data.insert("archive_bytes",double(zipBytes));
    const auto endsWith=[](const QStringList& names,const QString& suffix){
        for(const auto& n:names)if(n.compare(suffix,Qt::CaseInsensitive)==0 || n.endsWith('_'+suffix,Qt::CaseInsensitive) || n.endsWith(suffix,Qt::CaseInsensitive))return n;
        return QString();
    };
    QJsonArray formats;
    QStringList missingReports,missingZips;
    for(const auto& slot:formatSlots()) {
        const QString report=endsWith(jsons,slot.report);
        QJsonArray found;
        for(const auto& suffix:slot.zipSuffixes) {
            QString zip=endsWith(zips,suffix);
            if(zip.isEmpty())for(const auto& name:std::as_const(zips))if(name.contains(suffix.chopped(4),Qt::CaseInsensitive))zip=name;
            if(!zip.isEmpty())found.append(zip);
        }
        if(report.isEmpty())missingReports<<slot.report;
        if(found.size()<slot.zipSuffixes.size())missingZips<<slot.fabName;
        formats.append(QJsonObject{{"format",slot.fabName},{"report",report},{"expected_report",slot.report},{"archives",found},
                                   {"expected_archives",double(slot.zipSuffixes.size())}});
    }
    // The high-poly Blender report is copied by Package Builder but not used for a Fab format.
    data.insert("blend_generated_report",endsWith(jsons,QStringLiteral("MeshInfo_BlendGenerated.json")));
    data.insert("formats",formats);
    data.insert("missing_reports",QJsonArray::fromStringList(missingReports));
    data.insert("missing_archives",QJsonArray::fromStringList(missingZips));
    int images=0;
    const auto gallery=pack.isEmpty()?GalleryFolder{}:fabGallery(pack);
    if(!gallery.path.isEmpty() && QFileInfo(gallery.path).isDir())
        images=QDir(gallery.path).entryList({"*.jpg","*.jpeg","*.png"},QDir::Files).size();
    data.insert("media_gallery",QJsonObject{{"folder",QDir::toNativeSeparators(gallery.path)},{"images",images},
                                            {"source",gallery.motion?QStringLiteral("motion"):QStringLiteral("photoshop")}});
    return data;
}

QStringList formatArchives(const QString& packRoot,const QString& format) {
    const QString output=outputFolder(packRoot);
    QStringList found;
    if(output.isEmpty() || !QFileInfo(output).isDir())return found;
    for(const auto& slot:formatSlots()) {
        if(slot.fabName!=format)continue;
        // "_UE_Project.zip" also matches renamed copies such as Pack_01_X_UE_Project_5_8.zip.
        for(const auto& info:QDir(output).entryInfoList({"*.zip"},QDir::Files,QDir::Time)) {
            for(const auto& suffix:slot.zipSuffixes) {
                const QString stem=suffix.chopped(4);
                if(info.fileName().contains(stem,Qt::CaseInsensitive) && !found.contains(info.absoluteFilePath()))found<<info.absoluteFilePath();
            }
        }
    }
    return found;
}

bool isListingEditor(const QString& path) {return !listingId(path).isEmpty();}
QString listingId(const QString& path) {
    static const QRegularExpression editor(QStringLiteral(R"(^/portal/listings/([0-9a-fA-F-]{8,})(/|$))"));
    const auto match=editor.match(path);
    return match.hasMatch()?match.captured(1):QString();
}

BridgeClient::BridgeClient(BridgeConfig config):m_config(std::move(config)),m_token(m_config.resolvedToken()) {}

QJsonObject BridgeClient::request(const QByteArray& method,const QString& path,const QJsonObject& body,int timeoutMs,QString* error,int port) const {
    if(port<0)port=m_port;
    QNetworkAccessManager manager;
    manager.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(port).arg(path)));
    req.setRawHeader("Authorization","Bearer "+m_token.toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader,QStringLiteral("application/json"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    QNetworkReply* reply=method=="GET"?manager.get(req):manager.sendCustomRequest(req,method,QJsonDocument(body).toJson(QJsonDocument::Compact));
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer,&QTimer::timeout,&loop,&QEventLoop::quit);
    QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    timer.start(timeoutMs);
    loop.exec();
    if(!reply->isFinished()) {
        reply->abort();
        reply->deleteLater();
        *error=QStringLiteral("The bridge on port %1 did not answer in %2 s.").arg(port).arg(timeoutMs/1000.0,0,'f',1);
        return {};
    }
    const int code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray bytes=reply->readAll();
    const auto netError=reply->error();
    const QString netText=reply->errorString();
    reply->deleteLater();
    QJsonParseError parse;
    const auto doc=QJsonDocument::fromJson(bytes,&parse);
    const QJsonObject json=doc.object();
    if(code==0) {*error=QStringLiteral("No bridge on port %1 (%2).").arg(port).arg(netText);return {};}
    if(code==401) {*error=QStringLiteral("The bridge on port %1 refused the access token. Check the token in Settings → Marketplace.").arg(port);return json;}
    if(code>=400 || (netError!=QNetworkReply::NoError && json.isEmpty())) {
        *error=json.value("error").toString(QStringLiteral("HTTP %1 from the bridge: %2").arg(code).arg(netText));
        return json;
    }
    if(parse.error!=QJsonParseError::NoError) {*error=QStringLiteral("The bridge answered with invalid JSON.");return {};}
    return json;
}

QJsonObject BridgeClient::probe(int port,int timeoutMs,QString* error) const {
    const auto json=request("GET",QStringLiteral("/api/status"),{},timeoutMs,error,port);
    if(!error->isEmpty())return {};
    return json.value("result").toObject();
}

bool BridgeClient::connect(QString* error,QStringList* notes) {
    m_started=false;
    if(find(error,notes))return true;
    // A refused token means a bridge is there; starting another would not help.
    if(!m_config.autoStart || !launcher() || error->contains(QLatin1String("refused the access token")))return false;
    // One start at a time: calls arriving meanwhile wait and find the new bridge.
    QMutexLocker locker(&startLock());
    m_token=m_config.resolvedToken();
    QString again;
    if(find(&again,notes)) {error->clear();return true;}
    static QElapsedTimer last;
    if(!last.isValid() || last.elapsed()>kStartSeconds*1000) {
        QString why;
        if(!launcher()(m_config,&why)) {*error=why;return false;}
        last.start();
        m_started=true;
        if(notes)notes->append(QStringLiteral("No bridge answered: MeshFlow started it on port %1 in its own window.").arg(m_config.port));
    }
    QElapsedTimer waiting;
    waiting.start();
    while(waiting.elapsed()<kStartSeconds*1000) {
        pause(1000);
        m_token=m_config.resolvedToken();   // the first start creates the token file
        QString e;
        if(!find(&e,nullptr))continue;
        // The side panel needs a moment to find the new bridge.
        QElapsedTimer panel;
        panel.start();
        while(!m_panelConnected && panel.elapsed()<kPanelSeconds*1000) {
            pause(1500);
            find(&e,nullptr);
        }
        if(m_port<0)continue;
        error->clear();
        if(notes && !m_panelConnected)
            notes->append(QStringLiteral("The bridge runs, but the side panel has not connected: open FAB Publisher → Agent Control in Chrome."));
        return true;
    }
    last.invalidate();
    *error=QStringLiteral("MeshFlow started the bridge, but it did not answer on port %1 in %2 s. Look at the \"FAB Publisher Bridge\" window.")
               .arg(m_config.port).arg(kStartSeconds);
    return false;
}

bool BridgeClient::find(QString* error,QStringList* notes) {
    error->clear();
    m_port=-1;m_panelConnected=false;m_status={};
    if(m_token.isEmpty()) {
        *error=QStringLiteral("No access token: %1 does not exist and Settings → Marketplace has no token. Start the bridge once (npm run bridge) to create it.")
                   .arg(QDir::toNativeSeparators(m_config.tokenFile()));
        return false;
    }
    QList<int> ports{m_config.port};
    if(m_config.scanPorts) {
        const int last=QSettings().value(QStringLiteral("marketplace/last_port")).toInt();
        if(last>0 && !ports.contains(last))ports<<last;
        for(int p=kScanFirst;p<=kScanLast;++p)if(!ports.contains(p))ports<<p;
    }
    int firstReachable=-1;
    QJsonObject firstStatus;
    QString firstError;
    for(int i=0;i<ports.size();++i) {
        QString e;
        // The configured and last ports may be slow to answer (the panel is asked); the scan is quick.
        const auto status=probe(ports.at(i),i<2?15000:1500,&e);
        if(!e.isEmpty()) {if(i==0)firstError=e;else if(e.contains("access token") && firstError.isEmpty())firstError=e;continue;}
        if(firstReachable<0) {firstReachable=ports.at(i);firstStatus=status;}
        if(status.value("bridge").toObject().value("connected").toBool()) {
            m_port=ports.at(i);m_status=status;m_panelConnected=true;
            if(notes && m_port!=m_config.port)notes->append(QStringLiteral("The side panel is connected to the bridge on port %1 (configured: %2).").arg(m_port).arg(m_config.port));
            QSettings().setValue(QStringLiteral("marketplace/last_port"),m_port);
            return true;
        }
    }
    if(firstReachable>0) {
        m_port=firstReachable;m_status=firstStatus;
        if(notes)notes->append(QStringLiteral("A bridge answers on port %1, but no side panel is connected to it.").arg(firstReachable));
        return true;
    }
    *error=firstError.contains("access token")?firstError
        :QStringLiteral("No FAB Publisher bridge answers on ports %1 and %2-%3. Start it with Start Bridge or npm run bridge.").arg(m_config.port).arg(kScanFirst).arg(kScanLast);
    return false;
}

QJsonObject BridgeClient::execute(const QString& tool,const QJsonObject& arguments,const std::atomic_bool* cancel,QString* error,int timeoutMs) {
    if(m_port<0) {*error=QStringLiteral("Not connected to the bridge.");return {};}
    const QJsonObject body{{"tool",tool},{"arguments",arguments},{"wait",true},{"waitMs",20000}};
    auto outcome=request("POST",QStringLiteral("/api/automation/execute"),body,30000,error);
    if(!error->isEmpty())return outcome;
    const QString id=outcome.value("operationId").toString();
    QElapsedTimer elapsed;
    elapsed.start();
    bool cancelSent=false;
    while(outcome.value("status").toString()==QLatin1String("running")) {
        if(cancel && cancel->load() && !cancelSent) {
            QString ignored;
            request("POST",QStringLiteral("/api/automation/cancel"),{{"operationId",id}},15000,&ignored);
            cancelSent=true;
        }
        if(elapsed.elapsed()>timeoutMs) {*error=QStringLiteral("%1 is still running after %2 min; check the Fab tab.").arg(tool).arg(timeoutMs/60000);return outcome;}
        QThread::msleep(700);
        const auto op=request("GET",QStringLiteral("/api/operations/%1").arg(id),{},15000,error);
        if(!error->isEmpty())return outcome;
        outcome=QJsonObject{{"success",op.value("status").toString()==QLatin1String("completed")},{"operationId",id},{"status",op.value("status")}};
        if(op.contains("result"))outcome.insert("result",op.value("result"));
        if(op.contains("error"))outcome.insert("error",op.value("error"));
    }
    return outcome;
}

const QList<UploadStep>& uploadSteps() {
    static const QList<UploadStep> steps={
        {"create",1,"Create listing",{},true},
        {"info",2,"Main information",{},true},
        {"thumbnail",3,"Thumbnail (01_Thumbnail)",{},true},
        {"gallery",3,"Media gallery",{},true},
        {"model",3,"3D preview (GLB) in the gallery",{},true},
        {"format_ue",4,"Unreal Engine","Unreal Engine",true},
        {"format_blender",4,"Blender (Lowpoly)","Blender",true},
        {"format_fbx",4,"FBX","FBX",true},
        {"format_glb",4,"GLB","GLB",true},
        {"format_gltf_file",4,"GLTF","GLTF",true},
        {"format_uefn",4,"UEFN Source","UEFN Source",true},
        {"format_zbrush",4,"ZBrush","ZBrush",true},
        {"format_gltf",4,"GLTF, GLB, USDZ (converted from GLB)","GLTF, GLB, USDZ",true},
        {"submit",5,"Submit for review",{},true},
    };
    return steps;
}
QString uploadStatePath(const QString& packRoot) {
    const QString root=clean(packRoot);
    return root.isEmpty()?QString():root+QStringLiteral("/Marketplace/FabUpload.json");
}
QString listingDataPath(const QString& packRoot) {
    const QString root=clean(packRoot);
    return root.isEmpty()?QString():root+QStringLiteral("/Marketplace/FabListing.json");
}
QString previewModel(const QString& packRoot) {
    const QString pack=clean(packRoot);
    if(pack.isEmpty())return {};
    // Motion makes no GLB: the Motion folder is looked at first, the Photoshop folder keeps the chosen one.
    QStringList folders;
    if(const auto gallery=fabGallery(pack);gallery.motion)folders<<gallery.path;
    folders<<pack+QStringLiteral("/MediaGallery/FAB");
    for(const auto& folder:folders) {
        const QDir chosen(folder);
        const auto own=chosen.entryList({"*.glb"},QDir::Files,QDir::Name);
        if(!own.isEmpty())return own.size()==1?chosen.filePath(own.first()):QString();
    }
    const QDir exports(pack+QStringLiteral("/!Unreal/GLB"));
    const auto assets=exports.entryList({"*.glb"},QDir::Files,QDir::Name);
    return assets.isEmpty()?QString():exports.filePath(assets.first());
}
int packAssetCount(const QString& packRoot) {
    const auto read=[](const QString& path) {
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly))return QJsonObject();
        QByteArray bytes=file.readAll();
        if(bytes.startsWith("\xEF\xBB\xBF"))bytes.remove(0,3);
        return QJsonDocument::fromJson(bytes).object();
    };
    const QString root=clean(packRoot);
    if(root.isEmpty())return 0;
    const auto reports=QDir(outputFolder(root)).entryInfoList({"*ProjectInfoUE.json"},QDir::Files,QDir::Time);
    if(!reports.isEmpty())
        if(const int assets=read(reports.first().absoluteFilePath()).value("geometry").toObject().value("assets").toInt();assets>0)return assets;
    return int(read(root+QStringLiteral("/!Blend/MeshInfo_BlendFinal.json")).value("assets").toArray().size());
}
GalleryFolder fabGallery(const QString& packRoot) {
    const QString pack=clean(packRoot);
    const QString motion=pack+QStringLiteral("/Output/MediaGallery/FAB");
    if(!pack.isEmpty() && QFileInfo(motion+QStringLiteral("/gallery.manifest.json")).isFile())return {motion,true};
    return {pack+QStringLiteral("/MediaGallery/FAB"),false};
}
int pageFirstAsset(const QString& fileName) {
    static const QRegularExpression multi(QStringLiteral(R"(^\d+_Asset_Multi_View_x(\d+)_(\d+)\.)"),QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression render(QStringLiteral(R"(^\d+_Unreal_Render_(\d+)\.)"),QRegularExpression::CaseInsensitiveOption);
    if(const auto m=multi.match(fileName);m.hasMatch())return (m.captured(2).toInt()-1)*m.captured(1).toInt()+1;
    if(const auto m=render.match(fileName);m.hasMatch())return (m.captured(1).toInt()-1)*2+1;
    return 0;
}
// The images of the pack's gallery folder (root only): 01_Thumbnail* is the thumbnail, the other numbered ones the gallery.
QJsonObject mediaPlan(const QString& packRoot) {
    const auto source=fabGallery(packRoot);
    const QString folder=source.path;
    static const QRegularExpression thumb(QStringLiteral(R"(^01_Thumbnail(?:[_\-. ][^/\\]*)?\.(jpe?g|png)$)"),QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression numbered(QStringLiteral(R"(^(\d+)_.*\.(jpe?g|png)$)"),QRegularExpression::CaseInsensitiveOption);
    QStringList thumbnails;
    QList<QPair<int,QString>> gallery;
    for(const auto& f:QDir(folder).entryInfoList(QDir::Files,QDir::Name)) {
        if(thumb.match(f.fileName()).hasMatch()) {thumbnails<<f.fileName();continue;}
        const auto m=numbered.match(f.fileName());
        if(m.hasMatch() && m.captured(1).toInt()>=2)gallery<<qMakePair(m.captured(1).toInt(),f.fileName());
    }
    std::stable_sort(gallery.begin(),gallery.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    const int assets=packAssetCount(packRoot);
    QJsonArray names,skipped;
    for(const auto& g:gallery)(!source.motion && assets>0 && pageFirstAsset(g.second)>assets?skipped:names).append(g.second);
    return {{"folder",QDir::toNativeSeparators(folder)},{"source",source.motion?QStringLiteral("motion"):QStringLiteral("photoshop")},
            {"thumbnails",QJsonArray::fromStringList(thumbnails)},{"gallery",names},
            {"model",QDir::toNativeSeparators(previewModel(packRoot))},{"assets",assets},{"skipped",skipped}};
}
QJsonObject mediaArguments(const QJsonObject& plan,const QString& kind,bool replace) {
    QJsonObject arguments{{"kind",kind},{"folder",plan.value("folder")},{"replace",replace}};
    // The bridge reads the folder itself and, given an asset count, leaves out Photoshop pages by
    // their names. Motion names its render pages one per asset, so it must not get the count.
    const int assets=plan.value("assets").toInt();
    if(kind==QLatin1String("gallery") && assets>0 && plan.value("source").toString()!=QLatin1String("motion"))
        arguments.insert("assetCount",assets);
    return arguments;
}
QStringList uploadArchives(const QString& packRoot,const QString& stepId) {
    QString format;
    for(const auto& s:uploadSteps())if(s.id==stepId)format=s.format;
    QStringList archives=formatArchives(packRoot,format);
    // Fab's Blender format gets the final lowpoly .blend files; the highpoly and sculpting sets stay out.
    if(stepId==QLatin1String("format_blender")) {
        QStringList low;
        for(const auto& a:archives)if(QFileInfo(a).fileName().contains(QLatin1String("_Blend_Lowpoly"),Qt::CaseInsensitive))low<<a;
        archives=low;
    }
    return archives;
}
QJsonObject unrealProjectVersion(const QString& packRoot) {
    const QString output=outputFolder(packRoot);
    const auto reports=QDir(output).entryInfoList({"*ProjectInfoUE.json"},QDir::Files,QDir::Time);
    if(reports.isEmpty())return {};
    QFile file(reports.first().absoluteFilePath());
    if(!file.open(QIODevice::ReadOnly))return {};
    const auto compat=QJsonDocument::fromJson(file.readAll()).object().value("compatibility_and_file_information").toObject();
    QJsonObject version;
    const QString title=compat.value("version_title").toString().trimmed().left(30);
    if(!title.isEmpty())version.insert("versionTitle",title);
    const auto engines=compat.value("supported_engine_versions").toArray();
    if(!engines.isEmpty())version.insert("engineVersions",engines);
    // No target platforms in the report: the platforms it was developed and verified on.
    auto platforms=compat.value("supported_target_platforms").toArray();
    if(platforms.isEmpty())platforms=compat.value("supported_development_platforms").toArray();
    if(!platforms.isEmpty())version.insert("targetPlatforms",platforms);
    return version;
}
QJsonObject loadUploadState(const QString& packRoot) {
    QFile file(uploadStatePath(packRoot));
    if(!file.open(QIODevice::ReadOnly))return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
bool saveUploadState(const QString& packRoot,const QJsonObject& state,QString* error) {
    const QString path=uploadStatePath(packRoot);
    if(path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) {*error=QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(path));return false;}
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(state).toJson(QJsonDocument::Indented))<0 || !file.commit()) {
        *error=QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(path));
        return false;
    }
    return true;
}
QJsonObject withUploadStep(QJsonObject state,const QString& step,const QString& status,const QString& message) {
    auto steps=state.value("steps").toObject();
    steps.insert(step,QJsonObject{{"status",status},{"message",message},{"at",QDateTime::currentDateTime().toString(Qt::ISODate)}});
    state.insert("steps",steps);
    state.insert("schema",1);
    return state;
}

namespace {
QJsonObject stringProperty(const QString& description) {return {{"type","string"},{"description",description}};}
QJsonObject boolProperty(const QString& description) {return {{"type","boolean"},{"description",description}};}

// Connects and returns the status, or fails with a message the UI can show as is.
bool connectBridge(BridgeClient& client,ToolContext& context,QString* error) {
    QStringList notes;
    if(!client.connect(error,&notes))return false;
    for(const auto& n:notes)context.info(n);
    return true;
}
// Pre-check before anything that changes the Fab page: panel connected, a listing editor open, nothing running.
QString checkEditor(const BridgeClient& client) {
    if(!client.panelConnected())
        return QStringLiteral("The FAB Publisher side panel is not connected. Open it in Chrome → Agent Control and tick Allow Agent Control.");
    const auto status=client.status();
    if(!status.value("busy").isNull() && !status.value("busy").toString().isEmpty())
        return QStringLiteral("The side panel is busy with %1. Wait for it or cancel it there.").arg(status.value("busy").toString());
    const QString path=status.value("page").toObject().value("path").toString();
    if(!isListingEditor(path))
        return QStringLiteral("No Fab listing editor is open (page: %1). Open the listing in Chrome (Publish → listing → Edit) first.").arg(path.isEmpty()?QStringLiteral("none checked"):path);
    return {};
}
// Makes the editor of a listing the active Chrome tab: the extension switches to the tab that
// already holds it or opens one. Empty when it is shown, else why not.
QString showListing(BridgeClient& client,const QString& id,ToolContext& context) {
    const auto openPath=[&](QString* error) {
        const auto read=client.execute(QStringLiteral("fab_get_page_state"),{},context.cancelFlag,error,60000);
        return read.value("result").toObject().value("page").toObject().value("path").toString();
    };
    const auto shown=[&id](const QString& path) {
        return listingId(path).compare(id,Qt::CaseInsensitive)==0 && (path.endsWith(QLatin1String("/edit")) || path.endsWith(QLatin1String("/edit/")));
    };
    QString error;
    QString path=openPath(&error);
    if(!error.isEmpty())return error;
    // Asked even when the editor's address is already open: the tab may show a format page,
    // which the extension brings back to the main view.
    if(!shown(path))context.info(QStringLiteral("Opening listing %1 in Chrome (its tab, or a new one)").arg(id.left(8)));
    const bool wasShown=shown(path);
    const auto outcome=client.execute(QStringLiteral("fab_open_listing"),{{"listingId",id}},context.cancelFlag,&error,120000);
    if(error.isEmpty() && outcome.value("status").toString()!=QLatin1String("completed")) {
        error=outcome.value("error").toString();
        if(error.isEmpty())error=outcome.value("result").toObject().value("message").toString(outcome.value("status").toString());
    }
    if(!error.isEmpty()) {
        // An extension or bridge without the tool cannot do it by itself.
        if(wasShown) {context.warning(QStringLiteral("Could not refresh the listing tab: %1").arg(error));return {};}
        const bool old=error.contains(QLatin1String("Unknown tool"),Qt::CaseInsensitive) || error.contains(QLatin1String("Unknown panel call"),Qt::CaseInsensitive);
        return QStringLiteral("Listing %1 could not be opened: %2%3").arg(id,error,old
            ?QStringLiteral(" Reload the extension in chrome://extensions and restart the FAB Publisher bridge (it needs 0.6.2).")
            :QStringLiteral(" Open https://www.fab.com/portal/listings/%1/edit in the active tab.").arg(id));
    }
    path=openPath(&error);
    if(!error.isEmpty())return error;
    return shown(path)?QString():QStringLiteral("Chrome shows %1, not the listing %2.").arg(path.isEmpty()?QStringLiteral("no Fab listing"):path,id);
}
// Tools that work on "the open listing" accept pack_root or listing_id and show that listing
// first. Without either the active tab is used, as before.
QString showRequested(BridgeClient& client,const QJsonObject& args,ToolContext& context) {
    QString id=args.value("listing_id").toString().trimmed();
    const QString pack=clean(args.value("pack_root").toString());
    if(!pack.isEmpty()) {
        const QString stored=loadUploadState(pack).value("listing_id").toString();
        if(stored.isEmpty() && id.isEmpty())return QStringLiteral("This pack has no Fab listing yet: run Create listing first.");
        if(!id.isEmpty() && !stored.isEmpty() && id.compare(stored,Qt::CaseInsensitive)!=0)
            return QStringLiteral("listing_id %1 is not the pack's listing %2.").arg(id,stored);
        if(id.isEmpty())id=stored;
    }
    if(id.isEmpty() || !client.panelConnected())return {};
    static const QRegularExpression valid(QStringLiteral("^[0-9a-fA-F-]{8,}$"));
    if(!valid.match(id).hasMatch())return QStringLiteral("Not a listing id: %1").arg(id);
    return showListing(client,id,context);
}
// The bridge outcome as a tool result: the panel reports failures as {ok:false,message}.
ToolResult outcomeResult(const QString& tool,const QJsonObject& outcome,const QString& error,ToolContext& context) {
    QJsonObject data{{"tool",tool},{"outcome",outcome}};
    if(!error.isEmpty())return ToolResult::failure(error,data);
    const QString status=outcome.value("status").toString();
    const auto result=outcome.value("result").toObject();
    if(status==QLatin1String("cancelled"))return ToolResult::cancel(data);
    if(status!=QLatin1String("completed")) {
        QString message=outcome.value("error").toString();
        if(message.isEmpty())message=result.value("message").toString();
        if(message.isEmpty())message=QStringLiteral("%1 %2.").arg(tool,status);
        return ToolResult::failure(message,data);
    }
    if(const QString message=result.value("message").toString();!message.isEmpty())context.info(message);
    return ToolResult::success(data);
}

ToolResult inspectTool(const QJsonObject& args,ToolContext&) {return ToolResult::success(inspectOutput(args.value("pack_root").toString()));}

ToolResult startBridgeTool(const QJsonObject&,ToolContext& context) {
    auto config=BridgeConfig::load();
    config.autoStart=true;   // asked for by name
    BridgeClient client(config);
    QString error;
    QStringList notes;
    if(!client.connect(&error,&notes))return ToolResult::failure(error,{{"reachable",false}});
    for(const auto& n:notes)context.info(n);
    return ToolResult::success({{"reachable",true},{"port",client.port()},{"panel_connected",client.panelConnected()},
                                {"started",client.started()}});
}

ToolResult statusTool(const QJsonObject&,ToolContext& context) {
    BridgeClient client(BridgeConfig::load());
    QString error;
    QJsonObject data{{"token_file",QDir::toNativeSeparators(BridgeConfig::load().tokenFile())}};
    if(!connectBridge(client,context,&error)) {data.insert("reachable",false);return ToolResult::failure(error,data);}
    auto status=client.status();
    data.insert("reachable",true);
    data.insert("port",client.port());
    data.insert("panel_connected",client.panelConnected());
    data.insert("status",status);
    if(client.panelConnected()) {
        // A fresh read of the open tab (the status holds the panel's last check only).
        QString e;
        const auto read=client.execute(QStringLiteral("fab_get_page_state"),{},context.cancelFlag,&e,60000);
        if(e.isEmpty() && read.value("status").toString()==QLatin1String("completed")) {
            const auto fresh=read.value("result").toObject();
            data.insert("page",fresh.value("page").toObject());
            if(!fresh.value("ok").toBool(true))data.insert("page_message",fresh.value("message").toString());
        } else {
            data.insert("page",status.value("page").toObject());
            data.insert("page_message",e.isEmpty()?read.value("error").toString():e);
        }
        const auto page=data.value("page").toObject();
        const QString path=page.value("path").toString();
        data.insert("listing_id",listingId(path));
        data.insert("listing_editor",isListingEditor(path));
        const QString pageTitle=page.value("title").toString().trimmed();
        const QString productTitle=status.value("product").toObject().value("title").toString().trimmed();
        data.insert("title_match",!pageTitle.isEmpty() && pageTitle==productTitle);
    }
    return ToolResult::success(data);
}

ToolResult importReportsTool(const QJsonObject& args,ToolContext& context) {
    const QString output=outputFolder(args.value("pack_root").toString());
    if(output.isEmpty() || !QFileInfo(output).isDir())return ToolResult::failure(QStringLiteral("Output folder not found: %1").arg(QDir::toNativeSeparators(output)));
    const auto inventory=inspectOutput(args.value("pack_root").toString());
    for(const auto& m:inventory.value("missing_reports").toArray())context.warning(QStringLiteral("%1 is missing in Output; its format keeps the panel's current data.").arg(m.toString()));
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    const QString mode=args.value("mode").toString()==QLatin1String("range")?QStringLiteral("range"):QStringLiteral("average");
    context.info(QStringLiteral("Importing the reports of %1 (%2) into the side panel").arg(QDir::toNativeSeparators(output),mode));
    const auto outcome=client.execute(QStringLiteral("fab_import_reports"),{{"outputDir",QDir::toNativeSeparators(output)},{"mode",mode}},context.cancelFlag,&error);
    auto result=outcomeResult(QStringLiteral("fab_import_reports"),outcome,error,context);
    for(const auto& note:outcome.value("result").toObject().value("notes").toArray())context.info(note.toString());
    if(result.ok) {
        // What the panel holds now.
        QString e;
        const auto status=client.execute(QStringLiteral("fab_get_status"),{},context.cancelFlag,&e,60000);
        result.data.insert("product",status.value("result").toObject().value("product").toObject());
    }
    return result;
}

ToolResult fillFormatsTool(const QJsonObject& args,ToolContext& context) {
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(const auto problem=showRequested(client,args,context);!problem.isEmpty())return ToolResult::failure(problem);
    if(const auto problem=checkEditor(client);!problem.isEmpty())return ToolResult::failure(problem);
    QJsonObject arguments;
    if(args.value("formats").isArray() && !args.value("formats").toArray().isEmpty())arguments.insert("formats",args.value("formats"));
    context.info(QStringLiteral("Filling the Included formats of %1").arg(client.status().value("page").toObject().value("title").toString()));
    const auto outcome=client.execute(QStringLiteral("fab_fill_formats"),arguments,context.cancelFlag,&error);
    auto result=outcomeResult(QStringLiteral("fab_fill_formats"),outcome,error,context);
    const auto formats=outcome.value("result").toObject().value("results").toObject();
    for(auto it=formats.begin();it!=formats.end();++it) {
        const auto r=it.value().toObject();
        const auto issues=r.value("issues").toArray();
        context.log(issues.isEmpty()?LogLevel::Info:LogLevel::Warning,QStringLiteral("%1: %2 values updated%3").arg(it.key()).arg(r.value("updated").toInt())
            .arg(issues.isEmpty()?QString():QStringLiteral(", %1 issue(s)").arg(issues.size())));
        for(const auto& issue:issues)context.warning(QStringLiteral("%1: %2").arg(it.key(),issue.toString()));
    }
    // The panel marks the run failed when any format has issues; the values it did write stay.
    if(!result.ok && !formats.isEmpty() && error.isEmpty()) {
        result.error=QStringLiteral("Some format fields were not updated; see the issues.");
    }
    result.data.insert("formats",formats);
    return result;
}

ToolResult fillListingTool(const QJsonObject& args,ToolContext& context) {
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(const auto problem=showRequested(client,args,context);!problem.isEmpty())return ToolResult::failure(problem);
    if(const auto problem=checkEditor(client);!problem.isEmpty())return ToolResult::failure(problem);
    const auto product=client.status().value("product").toObject();
    if(!product.value("valid").toBool())return ToolResult::failure(QStringLiteral("The side panel's product is not valid: %1")
        .arg(product.value("issues").toVariant().toStringList().join("; ")));
    QJsonObject arguments{{"thumbnail",false},{"gallery",false}};
    if(args.contains("replace_tags"))arguments.insert("replaceTags",args.value("replace_tags").toBool());
    context.info(QStringLiteral("Filling title, description and Fab settings from the panel product \"%1\"").arg(product.value("title").toString()));
    const auto outcome=client.execute(QStringLiteral("fab_fill_all"),arguments,context.cancelFlag,&error);
    return outcomeResult(QStringLiteral("fab_fill_all"),outcome,error,context);
}

ToolResult replaceFileTool(const QJsonObject& args,ToolContext& context) {
    const QString format=args.value("format").toString();
    bool known=false;
    for(const auto& slot:formatSlots())known=known || slot.fabName==format;
    if(!known)return ToolResult::failure(QStringLiteral("Unknown Fab format \"%1\".").arg(format));
    const QFileInfo file(clean(args.value("file").toString()));
    if(!file.isFile() || file.suffix().compare("zip",Qt::CaseInsensitive)!=0)
        return ToolResult::failure(QStringLiteral("Not a .zip file: %1").arg(QDir::toNativeSeparators(file.absoluteFilePath())));
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    if(const auto problem=showRequested(client,args,context);!problem.isEmpty())return ToolResult::failure(problem);
    // The panel forgets its last page check whenever the tab reloads: read the open tab now.
    const auto read=client.execute(QStringLiteral("fab_get_page_state"),{},context.cancelFlag,&error,60000);
    if(!error.isEmpty())return ToolResult::failure(error);
    const auto page=read.value("result").toObject().value("page").toObject();
    if(!isListingEditor(page.value("path").toString()))
        return ToolResult::failure(QStringLiteral("No Fab listing editor is open in the active Chrome tab (page: %1).")
                                       .arg(page.value("path").toString().isEmpty()?QStringLiteral("unknown"):page.value("path").toString()));
    QJsonObject arguments{{"format",format},{"path",QDir::toNativeSeparators(file.absoluteFilePath())}};
    const QString version=args.value("version_title").toString().trimmed();
    if(!version.isEmpty())arguments.insert("versionTitle",version);
    context.info(QStringLiteral("Replacing the %1 file of listing %2 with %3 (%4). Keep the Fab tab and the side panel open until Fab lists the new file.")
                     .arg(format,listingId(page.value("path").toString()).left(8),file.fileName(),Package::formatBytes(file.size())));
    // Upload time depends on the connection: allow an hour.
    const auto outcome=client.execute(QStringLiteral("fab_replace_format_file"),arguments,context.cancelFlag,&error,3600000);
    auto result=outcomeResult(QStringLiteral("fab_replace_format_file"),outcome,error,context);
    result.data.insert("format",format);
    result.data.insert("file",QDir::toNativeSeparators(file.absoluteFilePath()));
    result.data.insert("message",outcome.value("result").toObject().value("message").toString());
    return result;
}

// Submits the listing open in Chrome for review. The extension asks the person at the side panel
// to approve this call before it presses anything in Fab.
ToolResult submitTool(const QJsonObject& args,ToolContext& context) {
    const QString publication=args.value("publication").toString(QStringLiteral("automatic"));
    if(publication!=QLatin1String("automatic") && publication!=QLatin1String("manual"))
        return ToolResult::failure(QStringLiteral("publication must be automatic or manual."));
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    if(const auto problem=showRequested(client,args,context);!problem.isEmpty())return ToolResult::failure(problem+QStringLiteral(" Nothing was submitted."));
    const auto read=client.execute(QStringLiteral("fab_get_page_state"),{},context.cancelFlag,&error,60000);
    if(!error.isEmpty())return ToolResult::failure(error);
    const QString path=read.value("result").toObject().value("page").toObject().value("path").toString();
    const QString id=listingId(path);
    if(id.isEmpty() || !path.endsWith(QLatin1String("/edit")))
        return ToolResult::failure(QStringLiteral("Open the listing editor (…/edit) in the active Chrome tab first (page: %1).").arg(path.isEmpty()?QStringLiteral("unknown"):path));
    const QString expected=args.value("listing_id").toString().trimmed();
    if(!expected.isEmpty() && expected!=id)
        return ToolResult::failure(QStringLiteral("The open listing is %1, not %2. Nothing was submitted.").arg(id,expected));
    context.info(QStringLiteral("Listing %1: approve Submit for review in the Chrome side panel (5 minutes; sent at once if auto-approve is on there), %2 publication.").arg(id.left(8),publication));
    const auto outcome=client.execute(QStringLiteral("fab_submit_for_review"),{{"listingId",id},{"publication",publication}},context.cancelFlag,&error,480000);
    auto result=outcomeResult(QStringLiteral("fab_submit_for_review"),outcome,error,context);
    // From the Upload to Fab panel: stage 5 of the pack's upload.
    if(const QString pack=clean(args.value("pack_root").toString());!pack.isEmpty() && QFileInfo(pack).isDir()) {
        auto state=loadUploadState(pack);
        if(state.value("listing_id").toString()==id) {
            const QString message=result.ok?QStringLiteral("Submitted for review, %1 publication").arg(publication)
                                           :result.cancelled?QStringLiteral("Cancelled; nothing submitted"):result.error;
            state=withUploadStep(state,QStringLiteral("submit"),result.ok?QStringLiteral("done"):QStringLiteral("failed"),message);
            QString e;if(!saveUploadState(pack,state,&e))context.warning(e);
        }
    }
    result.data.insert("listing_id",id);
    result.data.insert("publication",publication);
    result.data.insert("message",outcome.value("result").toObject().value("message").toString());
    return result;
}

ToolResult uploadStateTool(const QJsonObject& args,ToolContext&) {
    const QString pack=args.value("pack_root").toString();
    QJsonArray steps;
    for(const auto& s:uploadSteps())
        steps.append(QJsonObject{{"id",s.id},{"stage",s.stage},{"title",s.title},{"format",s.format},{"available",s.available}});
    return ToolResult::success({{"state_file",QDir::toNativeSeparators(uploadStatePath(pack))},{"state",loadUploadState(pack)},{"steps",steps}});
}

// Stage 1: a new, empty 3D draft on Fab. The id goes to <pack>/Marketplace/FabUpload.json.
ToolResult createListingTool(const QJsonObject& args,ToolContext& context) {
    const QString pack=clean(args.value("pack_root").toString());
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    auto state=loadUploadState(pack);
    const QString previous=state.value("listing_id").toString();
    if(!previous.isEmpty() && !args.value("force").toBool())
        return ToolResult::failure(QStringLiteral("This pack already has Fab listing %1 (%2). Continue with it, or create another one with force.")
                                       .arg(previous,QDir::toNativeSeparators(uploadStatePath(pack))),{{"listing_id",previous}});
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    const auto busy=client.status().value("busy");
    if(!busy.isNull() && !busy.toString().isEmpty())
        return ToolResult::failure(QStringLiteral("The side panel is busy with %1. Wait for it or cancel it there.").arg(busy.toString()));
    context.info(QStringLiteral("Creating a new Fab draft for %1: Chrome opens Fab Publisher in a new tab (Create Product → Single asset listing → 3D model).")
                     .arg(QFileInfo(pack).fileName()));
    const auto outcome=client.execute(QStringLiteral("fab_create_listing"),{},context.cancelFlag,&error,240000);
    auto result=outcomeResult(QStringLiteral("fab_create_listing"),outcome,error,context);
    const auto created=outcome.value("result").toObject();
    const QString id=created.value("listingId").toString();
    if(!result.ok || id.isEmpty()) {
        if(result.ok)result=ToolResult::failure(QStringLiteral("Fab did not report the new listing id; check Publisher Listings before retrying."),result.data);
        state=withUploadStep(state,QStringLiteral("create"),QStringLiteral("failed"),result.error);
        saveUploadState(pack,state,&error);
        return result;
    }
    if(!previous.isEmpty()) {
        // A new listing starts over: the old one's steps belong to it.
        auto older=state.value("previous_listings").toArray();
        older.append(QJsonObject{{"listing_id",previous},{"steps",state.value("steps")}});
        state.insert("previous_listings",older);
        state.remove("steps");
    }
    state.insert("pack",QFileInfo(pack).fileName());
    state.insert("listing_id",id);
    state.insert("listing_path",created.value("path").toString());
    state.insert("created_at",QDateTime::currentDateTime().toString(Qt::ISODate));
    state=withUploadStep(state,QStringLiteral("create"),QStringLiteral("done"),QStringLiteral("Draft %1").arg(id));
    if(!saveUploadState(pack,state,&error))return ToolResult::failure(QStringLiteral("Listing %1 was created, but %2").arg(id,error),result.data);
    rememberListing(id,pack);
    context.info(QStringLiteral("New listing %1 saved to %2").arg(id,QDir::toNativeSeparators(uploadStatePath(pack))));
    result.data.insert("listing_id",id);
    result.data.insert("state",state);
    return result;
}

// The pack's listing is shown in Chrome (opened when needed): returns an error text otherwise.
QString requirePackListing(BridgeClient& client,const QJsonObject& state,ToolContext& context,QString* id) {
    *id=state.value("listing_id").toString();
    if(id->isEmpty())return QStringLiteral("This pack has no Fab listing yet: run Create listing first.");
    return showListing(client,*id,context);
}

// Stage 2: the pack's FabListing.json → side panel → title, description and Fab settings of the pack's listing.
ToolResult fillInfoTool(const QJsonObject& args,ToolContext& context) {
    const QString pack=clean(args.value("pack_root").toString());
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    const QString data=listingDataPath(pack);
    if(!QFileInfo(data).isFile())
        return ToolResult::failure(QStringLiteral("Write the listing data first: %1 (title, description, tags, category, prices).").arg(QDir::toNativeSeparators(data)));
    auto state=loadUploadState(pack);
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    QString id;
    if(const auto problem=requirePackListing(client,state,context,&id);!problem.isEmpty())return ToolResult::failure(problem);
    rememberListing(id,pack);
    const auto fail=[&](const ToolResult& r){
        state=withUploadStep(state,QStringLiteral("info"),QStringLiteral("failed"),r.error);
        QString e;saveUploadState(pack,state,&e);
        return r;
    };
    context.info(QStringLiteral("Loading %1 into the side panel").arg(QDir::toNativeSeparators(data)));
    auto result=outcomeResult(QStringLiteral("fab_load_manifest"),
        client.execute(QStringLiteral("fab_load_manifest"),{{"path",QDir::toNativeSeparators(data)}},context.cancelFlag,&error,60000),error,context);
    if(!result.ok)return fail(result);
    // The format data comes with it now, so the format steps can fill their fields later.
    const QString output=outputFolder(pack);
    if(QFileInfo(output).isDir()) {
        const auto imported=client.execute(QStringLiteral("fab_import_reports"),{{"outputDir",QDir::toNativeSeparators(output)},{"mode","average"}},context.cancelFlag,&error,120000);
        result=outcomeResult(QStringLiteral("fab_import_reports"),imported,error,context);
        if(!result.ok)return fail(result);
        for(const auto& note:imported.value("result").toObject().value("notes").toArray())context.info(note.toString());
    }
    if(context.isCancelled())return ToolResult::cancel();
    context.info(QStringLiteral("Filling title, description, category, prices, tags and AI disclosure of listing %1").arg(id.left(8)));
    result=outcomeResult(QStringLiteral("fab_fill_all"),
        client.execute(QStringLiteral("fab_fill_all"),{{"thumbnail",false},{"gallery",false}},context.cancelFlag,&error),error,context);
    if(!result.ok)return fail(result);
    // Read back: title and description as Fab shows them, and Fab's own errors (media and formats come later).
    const auto check=client.execute(QStringLiteral("fab_validate_listing"),{},context.cancelFlag,&error,120000);
    const auto page=check.value("result").toObject().value("result").toObject().value("page").toObject();
    for(const auto& e:page.value("errors").toArray())context.warning(QStringLiteral("Fab: %1").arg(e.toString()));
    const QString checkMessage=check.value("result").toObject().value("message").toString();
    if(!checkMessage.isEmpty())context.info(checkMessage);
    const QString title=page.value("title").toString();
    state=withUploadStep(state,QStringLiteral("info"),QStringLiteral("done"),title.isEmpty()?QStringLiteral("Filled"):title);
    if(!saveUploadState(pack,state,&error))context.warning(error);
    result.data.insert("listing_id",id);
    result.data.insert("page",page);
    return result;
}

// One .glb into the Media gallery of the pack's listing (already checked to be open). Records the step.
ToolResult sendPreviewModel(BridgeClient& client,const QString& pack,QJsonObject& state,const QString& file,ToolContext& context) {
    const QFileInfo info(file);
    context.info(QStringLiteral("Uploading the 3D preview %1 (%2) to the Media gallery").arg(info.fileName(),Package::formatBytes(info.size())));
    QString error;
    const auto outcome=client.execute(QStringLiteral("fab_upload_model"),{{"path",QDir::toNativeSeparators(info.absoluteFilePath())}},context.cancelFlag,&error,1800000);
    auto result=outcomeResult(QStringLiteral("fab_upload_model"),outcome,error,context);
    const QString message=result.ok?outcome.value("result").toObject().value("message").toString(info.fileName()):result.error;
    state=withUploadStep(state,QStringLiteral("model"),result.ok?QStringLiteral("done"):result.cancelled?QStringLiteral("cancelled"):QStringLiteral("failed"),message);
    if(!saveUploadState(pack,state,&error))context.warning(error);
    result.data.insert("model",QDir::toNativeSeparators(info.absoluteFilePath()));
    return result;
}
ToolResult uploadModelTool(const QJsonObject& args,const QString& pack,ToolContext& context) {
    const QString given=args.value("file").toString().trimmed();
    const QString file=given.isEmpty()?previewModel(pack):clean(given);
    if(file.isEmpty())return ToolResult::failure(QStringLiteral("No 3D preview: put one .glb into <pack>/MediaGallery/FAB or export <pack>/!Unreal/GLB."));
    if(!QFileInfo(file).isFile() || QFileInfo(file).suffix().compare("glb",Qt::CaseInsensitive)!=0)
        return ToolResult::failure(QStringLiteral("Not a .glb file: %1").arg(QDir::toNativeSeparators(file)));
    auto state=loadUploadState(pack);
    // Every upload adds another model to the gallery: only on request.
    if(state.value("steps").toObject().value("model").toObject().value("status").toString()==QLatin1String("done") && !args.value("force").toBool())
        return ToolResult::failure(QStringLiteral("The 3D preview was already uploaded. Remove it in Fab and run again with force."));
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    QString id;
    if(const auto problem=requirePackListing(client,state,context,&id);!problem.isEmpty())return ToolResult::failure(problem);
    return sendPreviewModel(client,pack,state,file,context);
}

// Stage 3: thumbnail or gallery images of the pack to its listing (it must be open in Chrome).
ToolResult uploadMediaTool(const QJsonObject& args,ToolContext& context) {
    const QString pack=clean(args.value("pack_root").toString());
    const QString kind=args.value("kind").toString();
    if(kind!=QLatin1String("thumbnail") && kind!=QLatin1String("gallery") && kind!=QLatin1String("model"))
        return ToolResult::failure(QStringLiteral("kind must be thumbnail, gallery or model."));
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    if(kind==QLatin1String("model"))return uploadModelTool(args,pack,context);
    const auto plan=mediaPlan(pack);
    const auto names=plan.value(kind==QLatin1String("thumbnail")?"thumbnails":"gallery").toArray();
    if(names.isEmpty())return ToolResult::failure(QStringLiteral("No %1 images in %2.").arg(kind,plan.value("folder").toString()));
    auto state=loadUploadState(pack);
    const bool again=state.value("steps").toObject().value(kind).toObject().value("status").toString()==QLatin1String("done");
    // replace: the thumbnail is changed, the gallery is cleared in Fab and uploaded again from the folder.
    const bool replace=args.value("replace").toBool();
    // A second gallery upload without replace adds the images again: only on request.
    if(kind==QLatin1String("gallery") && again && !replace && !args.value("force").toBool())
        return ToolResult::failure(QStringLiteral("The gallery of this listing was already uploaded. Run it with replace to delete the gallery in Fab and upload the folder again."));
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    QString id;
    if(const auto problem=requirePackListing(client,state,context,&id);!problem.isEmpty())return ToolResult::failure(problem);
    const auto arguments=mediaArguments(plan,kind,kind==QLatin1String("thumbnail")?again || replace || args.value("force").toBool():replace);
    if(kind==QLatin1String("gallery")) {
        if(const auto skipped=plan.value("skipped").toArray();!skipped.isEmpty()) {
            QStringList pages;
            for(const auto& page:skipped)pages<<page.toString();
            context.info(QStringLiteral("%1 asset(s): %2 page(s) made for more assets are left out: %3")
                             .arg(plan.value("assets").toInt()).arg(pages.size()).arg(pages.join(", ")));
        }
    }
    context.info(QStringLiteral("%1 %2 %3 image(s) from %4 to listing %5").arg(replace && kind==QLatin1String("gallery")?QStringLiteral("Replacing the gallery with"):QStringLiteral("Uploading"))
                     .arg(names.size()).arg(kind,plan.value("folder").toString(),id.left(8)));
    const auto outcome=client.execute(QStringLiteral("fab_upload_media"),arguments,context.cancelFlag,&error,1800000);
    auto result=outcomeResult(QStringLiteral("fab_upload_media"),outcome,error,context);
    const QString message=result.ok?outcome.value("result").toObject().value("message").toString(QStringLiteral("%1 image(s)").arg(names.size())):result.error;
    state=withUploadStep(state,kind,result.ok?QStringLiteral("done"):result.cancelled?QStringLiteral("cancelled"):QStringLiteral("failed"),message);
    // A replaced gallery lost its 3D preview too.
    if(kind==QLatin1String("gallery") && replace) {
        auto steps=state.value("steps").toObject();
        steps.remove(QStringLiteral("model"));
        state.insert("steps",steps);
    }
    if(!saveUploadState(pack,state,&error))context.warning(error);
    result.data.insert("files",names);
    // After the images: one GLB as the 3D preview (unless model=false or it is already there).
    if(kind!=QLatin1String("gallery") || !result.ok || !args.value("model").toBool(true))return result;
    if(state.value("steps").toObject().value("model").toObject().value("status").toString()==QLatin1String("done"))return result;
    const QString model=previewModel(pack);
    if(model.isEmpty()) {context.warning(QStringLiteral("No 3D preview added: the pack has no single .glb to use."));return result;}
    // 24 = Fab's gallery limit.
    if(names.size()>=24) {context.warning(QStringLiteral("No free gallery slot for the 3D preview: keep at most 23 gallery images."));return result;}
    if(context.isCancelled())return ToolResult::cancel(result.data);
    auto preview=sendPreviewModel(client,pack,state,model,context);
    if(!preview.ok) {
        preview.error=QStringLiteral("The gallery images are uploaded, but the 3D preview is not: %1").arg(preview.error);
        preview.data.insert("files",names);
        return preview;
    }
    result.data.insert("model",preview.data.value("model"));
    return result;
}

// GLTF, GLB, USDZ: Fab converts them itself from the GLB already on the listing (Select source file → Convert files).
ToolResult convertGltf(const QString& pack,ToolContext& context) {
    auto state=loadUploadState(pack);
    if(state.value("steps").toObject().value("format_glb").toObject().value("status").toString()!=QLatin1String("done"))
        context.warning(QStringLiteral("The GLB step is not marked done; Fab needs the GLB format on the listing as the conversion source."));
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    QString id;
    if(const auto problem=requirePackListing(client,state,context,&id);!problem.isEmpty())return ToolResult::failure(problem);
    context.info(QStringLiteral("Converted files of listing %1: source GLB → Confirm selection → Convert files").arg(id.left(8)));
    const auto outcome=client.execute(QStringLiteral("fab_convert_files"),{{"source","GLB"}},context.cancelFlag,&error,660000);
    auto result=outcomeResult(QStringLiteral("fab_convert_files"),outcome,error,context);
    const QString message=result.ok?outcome.value("result").toObject().value("message").toString():result.error;
    state=withUploadStep(state,QStringLiteral("format_gltf"),result.ok?QStringLiteral("done"):result.cancelled?QStringLiteral("cancelled"):QStringLiteral("failed"),message);
    QString e;if(!saveUploadState(pack,state,&e))context.warning(e);
    result.data.insert("message",message);
    return result;
}

// Stage 4: one format per step. Add new format with the Output archive, then fill its technical details
// from the panel data (imported in stage 2). A format already attached is only filled.
ToolResult addFormatTool(const QJsonObject& args,ToolContext& context) {
    const QString pack=clean(args.value("pack_root").toString());
    const QString stepId=args.value("step").toString();
    const UploadStep* step=nullptr;
    for(const auto& s:uploadSteps())if(s.id==stepId && s.stage==4)step=&s;
    if(!step)return ToolResult::failure(QStringLiteral("Unknown format step \"%1\".").arg(stepId));
    if(pack.isEmpty() || !QFileInfo(pack).isDir())return ToolResult::failure(QStringLiteral("Pack folder not found: %1").arg(pack));
    if(step->id==QLatin1String("format_gltf"))return convertGltf(pack,context);
    const QStringList archives=uploadArchives(pack,step->id);
    if(archives.isEmpty())return ToolResult::failure(QStringLiteral("No %1 archive in %2. Build it in Package Builder first.").arg(step->format,QDir::toNativeSeparators(outputFolder(pack))));
    QString zip=args.value("file").toString().trimmed();
    if(zip.isEmpty()) {
        if(archives.size()>1)return ToolResult::failure(QStringLiteral("Several %1 archives in Output (%2); name the file.").arg(step->format,archives.join(", ")),{{"archives",QJsonArray::fromStringList(archives)}});
        zip=archives.first();
    }
    auto state=loadUploadState(pack);
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    QString id;
    if(const auto problem=requirePackListing(client,state,context,&id);!problem.isEmpty())return ToolResult::failure(problem);
    const auto record=[&](const QString& status,const QString& message){
        state=withUploadStep(state,step->id,status,message);
        QString e;if(!saveUploadState(pack,state,&e))context.warning(e);
    };
    const QFileInfo file(zip);
    context.info(QStringLiteral("Adding %1 to listing %2 with %3 (%4). Keep the Fab tab and the side panel open.")
                     .arg(step->format,id.left(8),file.fileName(),Package::formatBytes(file.size())));
    QJsonObject arguments{{"format",step->format},{"path",QDir::toNativeSeparators(file.absoluteFilePath())}};
    if(step->format==QLatin1String("Unreal Engine")) {
        // Fab names the new project version after the file: give it the pack's title, engines and platforms.
        const auto version=unrealProjectVersion(pack);
        for(auto it=version.begin();it!=version.end();++it)arguments.insert(it.key(),it.value());
        context.info(QStringLiteral("Project version: %1").arg(QString::fromUtf8(QJsonDocument(version).toJson(QJsonDocument::Compact))));
    }
    const auto added=client.execute(QStringLiteral("fab_add_format"),arguments,context.cancelFlag,&error,3600000);
    auto result=outcomeResult(QStringLiteral("fab_add_format"),added,error,context);
    QString summary=added.value("result").toObject().value("message").toString();
    if(!result.ok) {
        if(result.cancelled) {record(QStringLiteral("cancelled"),QStringLiteral("Cancelled; check the format in Fab."));return result;}
        if(!result.error.contains(QLatin1String("already attached"))) {record(QStringLiteral("failed"),result.error);return result;}
        context.warning(QStringLiteral("%1 is already on the listing; filling its fields only.").arg(step->format));
        summary=QStringLiteral("%1 already attached").arg(step->format);
    }
    // Technical details from the panel's data for this format.
    const auto filled=client.execute(QStringLiteral("fab_fill_formats"),{{"formats",QJsonArray{step->format}}},context.cancelFlag,&error,600000);
    const auto results=filled.value("result").toObject().value("results").toObject().value(step->format).toObject();
    const auto issues=results.value("issues").toArray();
    for(const auto& issue:issues)context.warning(QStringLiteral("%1: %2").arg(step->format,issue.toString()));
    QString fields;
    if(filled.value("status").toString()==QLatin1String("completed") || !results.isEmpty())
        fields=QStringLiteral("%1 fields set%2").arg(results.value("updated").toInt()).arg(issues.isEmpty()?QString():QStringLiteral(", %1 issue(s)").arg(issues.size()));
    else fields=QStringLiteral("fields not filled (%1)").arg(error.isEmpty()?filled.value("error").toString():error);
    context.info(QStringLiteral("%1: %2").arg(step->format,fields));
    record(QStringLiteral("done"),QStringLiteral("%1 · %2").arg(summary,fields));
    result=ToolResult::success({{"format",step->format},{"file",QDir::toNativeSeparators(file.absoluteFilePath())},{"message",summary},{"fields",results}});
    return result;
}

ToolResult openListingTool(const QJsonObject& args,ToolContext& context) {
    if(args.value("pack_root").toString().isEmpty() && args.value("listing_id").toString().isEmpty())
        return ToolResult::failure(QStringLiteral("Give pack_root or listing_id."));
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(!client.panelConnected())return ToolResult::failure(checkEditor(client));
    if(const auto problem=showRequested(client,args,context);!problem.isEmpty())return ToolResult::failure(problem);
    return ToolResult::success({{"shown",true}});
}

ToolResult validateTool(const QJsonObject& args,ToolContext& context) {
    BridgeClient client(BridgeConfig::load());
    QString error;
    if(!connectBridge(client,context,&error))return ToolResult::failure(error);
    if(const auto problem=showRequested(client,args,context);!problem.isEmpty())return ToolResult::failure(problem);
    if(const auto problem=checkEditor(client);!problem.isEmpty())return ToolResult::failure(problem);
    const auto outcome=client.execute(QStringLiteral("fab_validate_listing"),{},context.cancelFlag,&error,120000);
    auto result=outcomeResult(QStringLiteral("fab_validate_listing"),outcome,error,context);
    if(!result.ok && result.error.contains(QLatin1String("unavailable"),Qt::CaseInsensitive))
        result.error+=QStringLiteral(" Fab may be showing a format page: click the product at the top of Fab's left panel to return to the main view.");
    const auto page=outcome.value("result").toObject().value("result").toObject().value("page").toObject();
    for(const auto& e:page.value("errors").toArray())context.warning(QStringLiteral("Fab: %1").arg(e.toString()));
    result.data.insert("page",page);
    return result;
}
}

void registerTools(ToolRegistry& registry) {
    const QJsonObject packProperty{{"pack_root",stringProperty("Finished asset pack with an Output folder, e.g. D:/Work/3D Stocks/3D Asset Packs/!FinalAssetPacks/01_Desert_Rocks")}};
    const QString bridgeNote=QStringLiteral(" Runs through the FAB Publisher Assistant bridge; it never submits the listing for review.");

    ToolDescriptor inspect;
    inspect.id="market.inspect_output";
    inspect.module="marketplace";
    inspect.title="Inspect Pack Output";
    inspect.description="Lists the pack's Output archives, the MeshInfo/ProjectInfo JSON per Fab format and the Fab gallery images "
                        "(MeshFlow Motion's Output/MediaGallery/FAB, else MediaGallery/FAB). Read-only, local.";
    inspect.inputSchema={{"type","object"},{"properties",packProperty},{"required",QJsonArray{"pack_root"}}};
    inspect.pathArguments={"pack_root"};
    registry.registerTool(inspect,inspectTool);

    ToolDescriptor start;
    start.id="market.start_bridge";
    start.module="marketplace";
    start.title="Start FAB Publisher Bridge";
    start.description="Starts the local FAB Publisher bridge (npm run bridge) when none answers and reports whether the side panel is "
                      "connected. Other market.* tools start it by themselves. Changes nothing on Fab.";
    start.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    registry.registerTool(start,startBridgeTool);

    ToolDescriptor status;
    status.id="market.bridge_status";
    status.module="marketplace";
    status.title="FAB Publisher Connection";
    status.description="Finds the FAB Publisher bridge, checks the side panel connection and reads the open Fab listing and the panel's product. Read-only."+bridgeNote;
    status.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    registry.registerTool(status,statusTool);

    auto importProperties=packProperty;
    importProperties.insert("mode",QJsonObject{{"type","string"},{"enum",QJsonArray{"average","range"}},
                                               {"description","average: mean of MID/HIGH meshes (default); range: min-max"}});
    ToolDescriptor import;
    import.id="market.import_reports";
    import.module="marketplace";
    import.title="Import Reports into FAB Publisher";
    import.description="Sends the Output MeshInfo/ProjectInfo JSON to the side panel, which fills its Included formats data. The Fab page is not changed."+bridgeNote;
    import.inputSchema={{"type","object"},{"properties",importProperties},{"required",QJsonArray{"pack_root"}}};
    import.pathArguments={"pack_root"};
    import.requiresConfirmation=true;
    registry.registerTool(import,importReportsTool);

    ToolDescriptor formats;
    formats.id="market.fill_formats";
    formats.module="marketplace";
    formats.title="Fill Included Formats on Fab";
    formats.description="Fills the technical details of the formats already attached to the open Fab listing from the panel's data."+bridgeNote;
    const QJsonObject target{{"pack_root",stringProperty("Optional: show this pack's listing first (opened when needed)")},
                             {"listing_id",stringProperty("Optional: show this listing first (opened when needed)")}};
    const auto withTarget=[&target](QJsonObject properties){
        for(auto it=target.begin();it!=target.end();++it)properties.insert(it.key(),it.value());
        return properties;
    };
    formats.inputSchema={{"type","object"},{"properties",withTarget({{"formats",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"}}},
                                                                                           {"description","Fab format names; empty = every format with data"}}}})}};
    formats.pathArguments={"pack_root"};
    formats.requiresConfirmation=true;
    registry.registerTool(formats,fillFormatsTool);

    ToolDescriptor listing;
    listing.id="market.fill_listing";
    listing.module="marketplace";
    listing.title="Fill Listing Fields on Fab";
    listing.description="Overwrites title and description and applies category, license, prices, tags and AI disclosure of the open Fab listing from the panel's product. No media."+bridgeNote;
    listing.inputSchema={{"type","object"},{"properties",withTarget({{"replace_tags",boolProperty("Remove the listing's current tags first (default: add)")}})}};
    listing.pathArguments={"pack_root"};
    listing.requiresConfirmation=true;
    registry.registerTool(listing,fillListingTool);

    ToolDescriptor replace;
    replace.id="market.replace_format_file";
    replace.module="marketplace";
    replace.title="Replace Format File on Fab";
    replace.description="Uploads a local .zip in place of the file of one Included format of the open Fab listing (Fab's Replace file), "
                        "e.g. the rebuilt Unreal Engine project. Finishes when Fab lists the new file name."+bridgeNote;
    replace.inputSchema={{"type","object"},{"properties",withTarget({
        {"format",QJsonObject{{"type","string"},{"description","Fab format: Unreal Engine, UEFN Source, Blender, FBX, GLB, GLTF or ZBrush"}}},
        {"file",stringProperty("Absolute path of the .zip, usually in <pack>/Output")},
        {"version_title",stringProperty("Unreal Engine only: Version Title of the project version, needed when the listing has several")}})},
        {"required",QJsonArray{"format","file"}}};
    replace.pathArguments={"file","pack_root"};
    replace.requiresConfirmation=true;
    registry.registerTool(replace,replaceFileTool);

    ToolDescriptor submit;
    submit.id="market.submit_for_review";
    submit.module="marketplace";
    submit.title="Submit Listing for Review";
    submit.description="Presses Fab's Submit for review on the listing open in Chrome and confirms Fab's dialog with the chosen publication "
                       "(automatic: Fab publishes when it passes review; manual: you publish). Runs only after a person approves it in the "
                       "FAB Publisher side panel, or has turned on auto-approval there.";
    submit.inputSchema={{"type","object"},{"properties",QJsonObject{
        {"publication",QJsonObject{{"type","string"},{"enum",QJsonArray{"automatic","manual"}},{"description","After the review (default automatic, as Fab)"}}},
        {"listing_id",stringProperty("Optional: the listing to submit; it is shown first, anything else is refused")},
        {"pack_root",stringProperty("Optional: the pack whose Marketplace/FabUpload.json records the submission (Upload to Fab stage 5)")}}}};
    submit.pathArguments={"pack_root"};
    submit.requiresConfirmation=true;
    submit.alwaysAsk=true; // agent control mode never sends a listing to review on its own
    registry.registerTool(submit,submitTool);

    ToolDescriptor uploadState;
    uploadState.id="market.upload_state";
    uploadState.module="marketplace";
    uploadState.title="Fab Upload State";
    uploadState.description="Lists the sub-steps of uploading the pack to Fab and their state from <pack>/Marketplace/FabUpload.json (listing id, done steps). Read-only, local.";
    uploadState.inputSchema={{"type","object"},{"properties",packProperty},{"required",QJsonArray{"pack_root"}}};
    uploadState.pathArguments={"pack_root"};
    registry.registerTool(uploadState,uploadStateTool);

    auto createProperties=packProperty;
    createProperties.insert("force",boolProperty("Create another listing although the pack already has one"));
    ToolDescriptor create;
    create.id="market.create_listing";
    create.module="marketplace";
    create.title="Create Fab Listing";
    create.description="Upload stage 1: creates a new, empty 3D single asset draft on Fab (new Chrome tab) and stores its id in "
                       "<pack>/Marketplace/FabUpload.json. Refuses when the pack already has a listing unless force is set."+bridgeNote;
    create.inputSchema={{"type","object"},{"properties",createProperties},{"required",QJsonArray{"pack_root"}}};
    create.pathArguments={"pack_root"};
    create.writesFiles=true;create.requiresConfirmation=true;
    registry.registerTool(create,createListingTool);

    ToolDescriptor info;
    info.id="market.fill_info";
    info.module="marketplace";
    info.title="Fill Main Information on Fab";
    info.description="Upload stage 2: loads <pack>/Marketplace/FabListing.json and the Output reports into the side panel, then fills title, "
                     "description, category, prices, tags and AI disclosure of the pack's listing (its tab is found or opened) and reads them back. No media."+bridgeNote;
    info.inputSchema={{"type","object"},{"properties",packProperty},{"required",QJsonArray{"pack_root"}}};
    info.pathArguments={"pack_root"};
    info.writesFiles=true;info.requiresConfirmation=true;
    registry.registerTool(info,fillInfoTool);

    auto mediaProperties=packProperty;
    mediaProperties.insert("kind",QJsonObject{{"type","string"},{"enum",QJsonArray{"thumbnail","gallery","model"}}});
    mediaProperties.insert("model",boolProperty("Gallery only (default true): after the images add one GLB as the 3D preview"));
    mediaProperties.insert("file",stringProperty("kind model: the .glb; default: the one in <pack>/MediaGallery/FAB, else the first of <pack>/!Unreal/GLB"));
    mediaProperties.insert("force",boolProperty("Replace the thumbnail / upload the gallery again (adds to the current gallery)"));
    mediaProperties.insert("replace",boolProperty("Thumbnail: change the current one. Gallery: delete every image in the Fab gallery, then upload the folder"));
    ToolDescriptor media;
    media.id="market.upload_media";
    media.module="marketplace";
    media.title="Upload Listing Images to Fab";
    media.description="Upload stage 3 from the pack's gallery folder: MeshFlow Motion's <pack>/Output/MediaGallery/FAB when it holds "
                      "gallery.manifest.json, else the Photoshop export <pack>/MediaGallery/FAB. thumbnail = 01_Thumbnail* there; gallery = "
                      "the other numbered images (root only, numeric order), then one GLB as the 3D preview (Upload → 3D models); model = only "
                      "that preview. In the Photoshop gallery, multi-view and render pages made for more assets than the pack has "
                      "(templates hold 20) are left out. "
                      "Goes to the pack's listing; its tab is found or opened."+bridgeNote;
    media.inputSchema={{"type","object"},{"properties",mediaProperties},{"required",QJsonArray{"pack_root","kind"}}};
    media.pathArguments={"pack_root","file"};
    media.writesFiles=true;media.requiresConfirmation=true;
    registry.registerTool(media,uploadMediaTool);

    auto formatProperties=packProperty;
    formatProperties.insert("step",QJsonObject{{"type","string"},{"description","Upload step: format_ue, format_blender, format_fbx, format_glb, format_gltf_file (the .gltf export), format_uefn, format_zbrush, format_gltf (converted GLTF, GLB, USDZ from the GLB)"}});
    formatProperties.insert("file",stringProperty("Optional .zip; default: the format's archive in <pack>/Output"));
    ToolDescriptor addFormat;
    addFormat.id="market.add_format";
    addFormat.module="marketplace";
    addFormat.title="Add Format on Fab";
    addFormat.description="Upload stage 4, one format: Add new format on the pack's listing with the Output archive (uploaded and confirmed in Fab), "
                          "then fills the format's technical details from the panel data. A format already attached is only filled."+bridgeNote;
    addFormat.inputSchema={{"type","object"},{"properties",formatProperties},{"required",QJsonArray{"pack_root","step"}}};
    addFormat.pathArguments={"pack_root"};
    addFormat.writesFiles=true;addFormat.requiresConfirmation=true;
    registry.registerTool(addFormat,addFormatTool);

    ToolDescriptor validate;
    validate.id="market.validate_listing";
    validate.module="marketplace";
    validate.title="Validate Fab Listing";
    validate.description="Checks title and description of the Fab listing and reads back its settings and errors. With pack_root or listing_id "
                         "that listing is shown first. Read-only."+bridgeNote;
    validate.inputSchema={{"type","object"},{"properties",withTarget({})}};
    validate.pathArguments={"pack_root"};
    registry.registerTool(validate,validateTool);
    ToolDescriptor open;
    open.id="market.open_listing";
    open.module="marketplace";
    open.title="Open Fab Listing";
    open.description="Shows a listing's editor in Chrome: switches to the tab that holds it or opens one. The other market.* tools with "
                     "pack_root or listing_id do this by themselves. Changes nothing on Fab."+bridgeNote;
    open.inputSchema={{"type","object"},{"properties",withTarget({})}};
    open.pathArguments={"pack_root"};
    registry.registerTool(open,openListingTool);
    // Listing preparation (local data only): listing.* tools of the Listing Editor.
    registerListingTools(registry);
}
}
