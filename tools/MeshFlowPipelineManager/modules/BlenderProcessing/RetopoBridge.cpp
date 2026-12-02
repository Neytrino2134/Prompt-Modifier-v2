#include "RetopoBridge.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace MeshFlow::Blender {
namespace {
std::optional<QJsonObject> readJson(const QString& path) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return std::nullopt;
    QJsonParseError error{};
    const auto document=QJsonDocument::fromJson(file.readAll(),&error);
    if(error.error!=QJsonParseError::NoError || !document.isObject())return std::nullopt;
    return document.object();
}
QStringList extensionsFor(const QString& format) {
    if(format==QLatin1String("USD"))return {"usd","usda","usdc"};
    if(format==QLatin1String("FBX"))return {"fbx"};
    if(format==QLatin1String("OBJ"))return {"obj"};
    if(format==QLatin1String("STL"))return {"stl"};
    if(format==QLatin1String("GLB"))return {"glb","gltf"};
    if(format==QLatin1String("3MF"))return {"3mf"};
    return {"usd","usda","usdc","fbx","obj","stl","glb","gltf","3mf"};
}
}

// --- configuration ------------------------------------------------------------------
QString WorkerConfig::defaultBlenderPath() {return QStringLiteral("D:/Blender Library/Blender/stable/blender-5.2.2-lts.d13f752e3b9c");}
QString WorkerConfig::defaultBootstrapScript() {return QStringLiteral("D:/Projects/AI-Retopo-Toolkit/scripts/agent/start_bridge.py");}
WorkerConfig WorkerConfig::load() {
    QSettings s;
    WorkerConfig c;
    c.blenderPath=s.value("blender/executable",defaultBlenderPath()).toString();
    c.bootstrapScript=s.value("blender/bootstrap_script",defaultBootstrapScript()).toString();
    c.addonPackage=s.value("blender/addon_package").toString();
    c.scriptsManifest=s.value("blender/scripts_manifest").toString();
    if(c.scriptsManifest.isEmpty()) {
        // The add-on's own approved scripts (Mesh Check / Mesh Repair) beside its bootstrap.
        const QString shipped=QFileInfo(c.bootstrapScript).absolutePath()+QStringLiteral("/scripts/manifest.json");
        if(QFileInfo(shipped).isFile())c.scriptsManifest=shipped;
    }
    return c;
}
void WorkerConfig::save() const {
    QSettings s;
    s.setValue("blender/executable",blenderPath);
    s.setValue("blender/bootstrap_script",bootstrapScript);
    s.setValue("blender/addon_package",addonPackage);
    s.setValue("blender/scripts_manifest",scriptsManifest);
}
QString WorkerConfig::blenderExecutable() const {
    const QFileInfo info(blenderPath.trimmed());
    if(blenderPath.trimmed().isEmpty())return {};
    if(info.isDir()) {
        const QFileInfo exe(QDir(info.absoluteFilePath()).filePath(QStringLiteral("blender.exe")));
        return exe.isFile()?QDir::toNativeSeparators(exe.absoluteFilePath()):QString();
    }
    return info.isFile()?QDir::toNativeSeparators(info.absoluteFilePath()):QString();
}
QStringList WorkerConfig::problems() const {
    QStringList result;
    if(blenderPath.trimmed().isEmpty())result<<QStringLiteral("Blender is not set: choose blender.exe or the Blender folder in Settings.");
    else if(blenderExecutable().isEmpty())result<<QStringLiteral("blender.exe not found at %1").arg(QDir::toNativeSeparators(blenderPath));
    if(!QFileInfo(bootstrapScript).isFile())result<<QStringLiteral("AI Retopo Toolkit bridge script not found: %1").arg(QDir::toNativeSeparators(bootstrapScript));
    if(!scriptsManifest.isEmpty() && !QFileInfo(scriptsManifest).isFile())result<<QStringLiteral("Approved scripts manifest not found: %1").arg(QDir::toNativeSeparators(scriptsManifest));
    return result;
}

// --- names ---------------------------------------------------------------------------
QString normalizeAssetName(const QString& value) {
    static const QRegularExpression separators(QStringLiteral("[^\\w]+"),QRegularExpression::UseUnicodePropertiesOption);
    QString joined=value.trimmed();
    joined.replace(separators,QStringLiteral("_"));
    QStringList words;
    for(const auto& word:joined.split('_',Qt::SkipEmptyParts))words<<word.left(1).toUpper()+word.mid(1);
    return words.join('_');
}
QString defaultAssetName(const QString& sourceDir) {
    QString name=QFileInfo(QDir::cleanPath(sourceDir)).fileName();
    static const QRegularExpression edges(QStringLiteral("^[! ]+|[! ]+$"));
    name.remove(edges);
    // The number in front orders the packs (it becomes the Name Index), not the assets.
    static const QRegularExpression number(QStringLiteral(R"(^\d+[\s_\-]+)"));
    if(const auto match=number.match(name);match.hasMatch() && !normalizeAssetName(name.mid(match.capturedLength())).isEmpty())
        name.remove(0,match.capturedLength());
    return normalizeAssetName(name);
}
QString workingBlendPath(const QString& sourceDir,const QString& assetName) {
    const QString name=normalizeAssetName(assetName);
    if(sourceDir.trimmed().isEmpty() || name.isEmpty())return {};
    static const QRegularExpression unsafe(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]"));
    QString safe=name;
    safe.replace(unsafe,QStringLiteral("_"));
    while(!safe.isEmpty() && (safe.endsWith(' ') || safe.endsWith('.')))safe.chop(1);
    while(!safe.isEmpty() && (safe.startsWith(' ') || safe.startsWith('.')))safe.remove(0,1);
    if(safe.isEmpty())safe=QStringLiteral("file");
    return QDir::toNativeSeparators(QDir(sourceDir).filePath(safe+QStringLiteral(".blend")));
}
int packNameIndex(const QString& sourceDir) {
    static const QRegularExpression leading(QStringLiteral("^[! ]*([0-9]+)(?=$|[ _.\\-])"));
    const auto match=leading.match(QFileInfo(QDir::cleanPath(sourceDir.trimmed())).fileName());
    if(!match.hasMatch())return -1;
    bool ok=false;
    const int index=match.captured(1).toInt(&ok);
    return ok && index<=9999?index:-1;
}
QString packBlendFile(const QString& sourceDir,const QString& assetName) {
    const QFileInfo folder(sourceDir.trimmed());
    if(sourceDir.trimmed().isEmpty() || !folder.isDir())return {};
    const QDir root(folder.absoluteFilePath());
    QStringList candidates{root.filePath(folder.fileName()+QStringLiteral(".blend"))};
    candidates<<workingBlendPath(root.absolutePath(),assetName.isEmpty()?defaultAssetName(sourceDir):assetName);
    for(const auto& path:std::as_const(candidates))
        if(!path.isEmpty() && QFileInfo(path).isFile())return QDir::toNativeSeparators(QDir::cleanPath(path));
    QStringList blends;
    for(const auto& name:root.entryList({"*.blend"},QDir::Files))
        if(!name.contains(QLatin1String("_Generated_"),Qt::CaseInsensitive))blends<<name;
    return blends.size()==1?QDir::toNativeSeparators(root.filePath(blends.first())):QString();
}
QStringList importFormats() {return {"AUTO","GLB","FBX","OBJ","STL","USD","3MF"};}

// --- Start Phase 2 options -----------------------------------------------------------
namespace {
QString indexText(int value) {return QStringLiteral("%1").arg(value,2,10,QChar('0'));}
int indexValue(const QJsonValue& value,int fallback) {
    if(value.isDouble())return value.toInt();
    bool ok=false;
    const int parsed=value.toString().toInt(&ok);
    return ok?parsed:fallback;
}
}
QJsonObject PipelineOptions::toJson() const {
    QJsonObject json{{"preset",preset},{"engine",engine},{"name_index",indexText(nameIndex)},{"version_index",indexText(versionIndex)},
                     {"export_fbx",exportFbx},{"export_glb",exportGlb},{"fbx_normal_maps",fbxNormalMaps},{"fbx_smoothing",fbxSmoothing}};
    json.insert("lod_preset",lodPreset);
    json.insert("render_lods",renderLods);
    json.insert("resize",resize);
    if(resize) {
        json.insert("resize_height",resizeHeight);
        json.insert("resize_mode",resizeMode);
    }
    if(zbrush()) {
        json.insert("skip_rebake",skipRebake);
        json.insert("topology_guard_high",topologyGuardHigh && !skipRebake);
    } else json.insert("resculpt_blend",resculptBlend);
    json.insert("temp_cleanup",tempCleanup);
    json.insert("autosave",autosave);
    json.insert("loose_parts",looseParts);
    json.insert("guard_highest",guardHighest);
    json.insert("uv_repair",uvRepair);
    json.insert("fix_source",fixSource);
    json.insert("render",render);
    json.insert("render_dimensions",renderDimensions);
    json.insert("export_gltf",exportGltf);
    if(exportGlb) {json.insert("glb_mode",glbMode);json.insert("glb_embed_textures",glbEmbedTextures);}
    if(exportGltf) {json.insert("gltf_mode",gltfMode);json.insert("gltf_embed_textures",gltfEmbedTextures);}
    return json;
}
PipelineOptions PipelineOptions::fromJson(const QJsonObject& json) {
    PipelineOptions o;
    o.preset=json.value("preset").toString(o.preset);
    o.skipRebake=json.value("skip_rebake").toBool(o.skipRebake);
    o.topologyGuardHigh=json.value("topology_guard_high").toBool(o.topologyGuardHigh);
    o.engine=json.value("engine").toString(o.engine);
    o.lodPreset=json.value("lod_preset").toString(o.lodPreset);
    o.renderLods=json.value("render_lods").toBool(o.renderLods);
    o.resize=json.value("resize").toBool(o.resize);
    o.resizeHeight=json.value("resize_height").toDouble(o.resizeHeight);
    o.resizeMode=json.value("resize_mode").toString(o.resizeMode);
    o.nameIndex=indexValue(json.value("name_index"),o.nameIndex);
    o.versionIndex=indexValue(json.value("version_index"),o.versionIndex);
    o.exportFbx=json.value("export_fbx").toBool(o.exportFbx);
    o.exportGlb=json.value("export_glb").toBool(o.exportGlb);
    o.fbxNormalMaps=json.value("fbx_normal_maps").toString(o.fbxNormalMaps);
    o.fbxSmoothing=json.value("fbx_smoothing").toString(o.fbxSmoothing);
    const auto flag=[&json](const char* key,bool& value){value=json.value(QLatin1String(key)).toBool(value);};
    flag("temp_cleanup",o.tempCleanup);
    flag("autosave",o.autosave);
    flag("loose_parts",o.looseParts);
    flag("guard_highest",o.guardHighest);
    flag("uv_repair",o.uvRepair);
    flag("fix_source",o.fixSource);
    flag("resculpt_blend",o.resculptBlend);
    flag("render",o.render);
    flag("render_dimensions",o.renderDimensions);
    flag("export_gltf",o.exportGltf);
    flag("glb_embed_textures",o.glbEmbedTextures);
    flag("gltf_embed_textures",o.gltfEmbedTextures);
    o.glbMode=json.value("glb_mode").toString(o.glbMode);
    o.gltfMode=json.value("gltf_mode").toString(o.gltfMode);
    return o;
}
QStringList PipelineOptions::startOptionKeys() {
    return {"temp_cleanup","autosave","loose_parts","guard_highest","uv_repair","fix_source","resculpt_blend",
            "render","render_dimensions","glb_mode","glb_embed_textures","gltf_mode","gltf_embed_textures"};
}
QStringList PipelineOptions::exportModes(const QString& engine,bool gltf) {
    if(engine==QLatin1String("UNITY"))
        return gltf?QStringList{"COMBINED","SHARED","ASSET_POSITIONS","SOURCE_AND_LODS"}
                   :QStringList{"SEPARATE","COMBINED","ASSET_POSITIONS","SOURCE_AND_LODS"};
    return gltf?QStringList{"COMBINED","SHARED","AUTO","ONLY_HIGH","ONLY_LOW","ASSET_POSITIONS","SOURCE_AND_LODS"}
               :QStringList{"COMBINED","SEPARATE","AUTO","ONLY_HIGH","ONLY_LOW","ASSET_POSITIONS","SOURCE_AND_LODS"};
}
QStringList PipelineOptions::problems() const {
    QStringList p;
    if(preset!=QLatin1String("UNREAL") && preset!=QLatin1String("UNREAL_ZBRUSH"))p<<QStringLiteral("Unknown preset %1").arg(preset);
    if(engine!=QLatin1String("FAB") && engine!=QLatin1String("UNITY"))p<<QStringLiteral("Pipeline must be Unreal (FAB) or Unity");
    if(nameIndex<0 || versionIndex<0 || versionIndex>9999 || nameIndex>(engine==QLatin1String("UNITY")?99:9999))
        p<<QStringLiteral("Name Index and Version Index must be numbers (Unity Name Index: 00–99)");
    if(!QStringList{"simple","standard","detailed","complex","custom"}.contains(lodPreset))
        p<<QStringLiteral("Unknown LOD preset");
    if(!exportFbx && !exportGlb && !exportGltf)p<<QStringLiteral("Choose FBX, GLB or GLTF");
    if(exportGlb && !exportModes(engine,false).contains(glbMode))p<<QStringLiteral("Unknown GLB mode for this pipeline");
    if(exportGltf && !exportModes(engine,true).contains(gltfMode))p<<QStringLiteral("Unknown GLTF mode for this pipeline");
    if(resize && !(resizeHeight>=0.001 && resizeHeight<=100000))p<<QStringLiteral("Resize height must be at least 0.001 m");
    if(resize && resizeMode!=QLatin1String("FIRST_FACTOR") && resizeMode!=QLatin1String("EACH_HEIGHT"))p<<QStringLiteral("Unknown resize method");
    if(!QStringList{"OPENGL","DIRECTX","BOTH"}.contains(fbxNormalMaps))p<<QStringLiteral("Unknown FBX normal maps mode");
    if(!QStringList{"FACE","EDGE","OFF"}.contains(fbxSmoothing))p<<QStringLiteral("Unknown FBX smoothing mode");
    return p;
}
QStringList PipelineOptions::stages() const {
    QStringList s{QStringLiteral("Restore and Processing"),QStringLiteral("Prepare LODs / Rename"),
                  QStringLiteral("Export Prepared Models"),QStringLiteral("Export Blend")};
    if(resize)s.insert(1,QStringLiteral("Resize Before LODs"));
    if(zbrush())s<<QStringLiteral("Export ZBrush / Build ZTL")<<QStringLiteral("Cleanup Temporary Collections / Mesh");
    if(render) {
        s<<QStringLiteral("Auto Render");
        if(renderDimensions)s<<QStringLiteral("Dimension Renders");
        if(renderLods)s<<QStringLiteral("LOD Renders");
    }
    if(tempCleanup)s<<QStringLiteral("Clear Temporary Files");
    return s;
}
QString PipelineOptions::summary() const {
    QStringList formats;
    if(exportFbx)formats<<QStringLiteral("FBX");
    if(exportGlb)formats<<QStringLiteral("GLB");
    if(exportGltf)formats<<QStringLiteral("GLTF");
    QString text=zbrush()?QStringLiteral("Unreal Export + ZBrush"):QStringLiteral("Unreal Export");
    if(zbrush() && skipRebake)text+=QStringLiteral(" (skip rebake)");
    text+=QStringLiteral(" · %1 · %2/%3 · %4").arg(engine==QLatin1String("UNITY")?QStringLiteral("Unity"):QStringLiteral("Unreal (FAB)"),
                                                   indexText(nameIndex),indexText(versionIndex),formats.join('+'));
    text+=QStringLiteral(" · LOD %1").arg(lodPreset);
    if(resize)text+=QStringLiteral(" · resize to %1 m (%2)").arg(resizeHeight,0,'f',3)
        .arg(resizeMode==QLatin1String("EACH_HEIGHT")?QStringLiteral("same height per asset"):QStringLiteral("first asset multiplier"));
    if(exportFbx && engine!=QLatin1String("UNITY"))text+=QStringLiteral(" · normals %1 · smoothing %2").arg(fbxNormalMaps.toLower(),fbxSmoothing.toLower());
    return text;
}
PipelineOptions PipelineOptions::load() {
    auto saved=QJsonDocument::fromJson(QSettings().value("blender/phase2_options").toByteArray()).object();
    // A choice saved before the dialog's current defaults keeps the pack naming and export
    // settings; the preset, rebake and resize start from the new defaults once.
    if(!saved.contains("temp_cleanup"))
        for(const auto* key:{"preset","skip_rebake","topology_guard_high","resize","resize_height","resize_mode"})saved.remove(QLatin1String(key));
    // Choices saved before every format became a default start with all of them once.
    if(saved.value("ui_version").toInt()<2)
        for(const auto* key:{"export_fbx","export_glb","export_gltf"})saved.remove(QLatin1String(key));
    saved.remove("version_index"); // every pack starts at version 01
    return fromJson(saved);
}
void PipelineOptions::save() const {
    auto json=toJson();
    json.insert("ui_version",2);
    QSettings().setValue("blender/phase2_options",QJsonDocument(json).toJson(QJsonDocument::Compact));
}

SourceCheck checkSource(const QString& sourceDir,const QString& assetName,const QString& importFormat) {
    SourceCheck check;
    const QFileInfo folder(sourceDir.trimmed());
    if(sourceDir.trimmed().isEmpty()) {check.errors<<QStringLiteral("Choose the pack folder.");return check;}
    if(!folder.isAbsolute()) {check.errors<<QStringLiteral("The pack folder must be an absolute path.");return check;}
    if(!folder.isDir()) {check.errors<<QStringLiteral("Folder does not exist: %1").arg(QDir::toNativeSeparators(sourceDir));return check;}
    if(!importFormats().contains(importFormat))check.errors<<QStringLiteral("Unsupported input format %1").arg(importFormat);
    const QString name=normalizeAssetName(assetName);
    if(name.isEmpty())check.errors<<QStringLiteral("Provide a usable asset name (letters or digits).");
    check.blendPath=workingBlendPath(folder.absoluteFilePath(),name);
    const QDir root(folder.absoluteFilePath());
    const QString marker=root.filePath(QStringLiteral("pack.layout.json"));
    QString meshRoot=root.absolutePath();
    if(QFileInfo::exists(marker)) {
        const auto layout=readJson(marker);
        const QFileInfo blend(root.filePath(folder.fileName()+QStringLiteral(".blend")));
        const QFileInfo sources(root.filePath(QStringLiteral("!SourceFiles")));
        check.prepared=layout && layout->value("version").toInt()==1
            && layout->value("blend").toString()==blend.fileName()
            && layout->value("source_dir").toString()==sources.fileName()
            && blend.isFile() && sources.isDir() && !blend.isSymLink() && !sources.isSymLink();
        if(!check.prepared) {
            check.errors<<QStringLiteral("The prepared pack layout is invalid.");
            return check;
        }
        check.blendPath=QDir::toNativeSeparators(blend.absoluteFilePath());
        meshRoot=sources.absoluteFilePath();
    }
    if(!name.isEmpty()) {
        const QDir& dir=root;
        const QString stem=QFileInfo(check.blendPath).completeBaseName();
        // An older project may be named after the folder while the asset name drops its number.
        QStringList stems{stem};
        if(!check.prepared && folder.fileName().compare(stem,Qt::CaseInsensitive)!=0)stems<<folder.fileName();
        for(const auto& candidate:std::as_const(stems)) {
            const QString blend=check.prepared?QString():dir.filePath(candidate+QStringLiteral(".blend"));
            if((!blend.isEmpty() && QFileInfo::exists(blend)) || !dir.entryList({candidate+QStringLiteral("_Generated_*.blend")},QDir::Files).isEmpty()
               || QFileInfo::exists(dir.filePath(candidate+QStringLiteral("_import_manifest.json")))) {
                check.errors<<QStringLiteral("A working project %1 already exists in this folder. The pipeline needs a fresh pack folder.").arg(candidate+QStringLiteral(".blend"));
                break;
            }
        }
    }
    const auto extensions=extensionsFor(importFormat);
    QDirIterator it(meshRoot,QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
    while(it.hasNext()) {
        const QString path=it.next();
        if(extensions.contains(QFileInfo(path).suffix().toLower()))check.meshes<<QDir::toNativeSeparators(root.relativeFilePath(path));
    }
    check.meshes.sort(Qt::CaseInsensitive);
    if(check.meshes.isEmpty())check.errors<<QStringLiteral("No supported source meshes (%1) in this folder or its subfolders.").arg(extensions.join(", "));
    return check;
}

QString newJobId() {return QUuid::createUuid().toString(QUuid::Id128);}
bool isValidJobId(const QString& id) {
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{32}$"));
    return pattern.match(id).hasMatch();
}

// --- session -------------------------------------------------------------------------
std::optional<QJsonObject> Session::info() const {return readJson(QDir(m_root).filePath(QStringLiteral("session.json")));}
double Session::heartbeatAge(double now) const {
    const auto data=info();
    if(!data)return -1;
    return qMax(0.0,now-data->value("updated_at").toDouble());
}
QString Session::submit(const QString& jobId,const QString& action,const QJsonObject& arguments) const {
    if(!isValidJobId(jobId))return QStringLiteral("Invalid job id");
    const QDir inbox(QDir(m_root).filePath(QStringLiteral("inbox")));
    if(!info() || !inbox.exists())return QStringLiteral("Blender has not created the session yet");
    const QJsonObject request{{"protocol",Protocol},{"action",action},{"arguments",arguments}};
    const QString temporary=inbox.filePath(jobId+QStringLiteral(".tmp"));
    const QString target=inbox.filePath(jobId+QStringLiteral(".json"));
    {
        QFile file(temporary);
        if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate))return file.errorString();
        if(file.write(QJsonDocument(request).toJson(QJsonDocument::Compact))<0)return file.errorString();
    }
    // Blender only picks up *.json, so the rename is the moment of submission.
    if(!QFile::rename(temporary,target)) {QFile::remove(temporary);return QStringLiteral("Could not move the request into the inbox");}
    return {};
}
QJsonObject Session::status(const QString& jobId) const {
    if(!isValidJobId(jobId))return {{"id",jobId},{"state","failed"},{"error","Invalid job id"}};
    const auto data=readJson(QDir(m_root).filePath(QStringLiteral("jobs/%1/status.json").arg(jobId)));
    return data?*data:QJsonObject{{"id",jobId},{"state","pending"}};
}
QString Session::logFile() const {return QDir(m_root).filePath(QStringLiteral("blender-console.log"));}

// --- processes -----------------------------------------------------------------------
bool processAlive(qint64 pid) {
    if(pid<=0)return false;
#ifdef Q_OS_WIN
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,DWORD(pid));
    if(!process)return GetLastError()==ERROR_ACCESS_DENIED; // exists but not ours to query
    const bool alive=WaitForSingleObject(process,0)==WAIT_TIMEOUT;
    CloseHandle(process);
    return alive;
#else
    return false;
#endif
}
bool terminateProcess(qint64 pid) {
#ifdef Q_OS_WIN
    HANDLE process=OpenProcess(PROCESS_TERMINATE,FALSE,DWORD(pid));
    if(!process)return false;
    const bool ok=TerminateProcess(process,1)!=0;
    CloseHandle(process);
    return ok;
#else
    Q_UNUSED(pid);
    return false;
#endif
}
double nowUnix() {return double(QDateTime::currentMSecsSinceEpoch())/1000.0;}

QString dataDirectory() {
    QString base=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if(base.isEmpty())base=QDir::tempPath()+QStringLiteral("/MeshFlow");
    return QDir(base).filePath(QStringLiteral("blender"));
}
QString createSessionDirectory(QString* error) {
    const QDir sessions(QDir(dataDirectory()).filePath(QStringLiteral("sessions")));
    if(!sessions.mkpath(QStringLiteral("."))) {if(error)*error=QStringLiteral("Cannot create %1").arg(sessions.path());return {};}
    for(int attempt=0;attempt<8;++attempt) {
        const QString name=QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))+QStringLiteral("-%1").arg(QRandomGenerator::global()->generate()%0xFFFFFF,6,16,QChar('0'));
        // mkdir (not mkpath) fails on an existing folder: every worker gets a new one.
        if(sessions.mkdir(name))return QDir::toNativeSeparators(sessions.filePath(name));
    }
    if(error)*error=QStringLiteral("Cannot create a new session folder in %1").arg(sessions.path());
    return {};
}

LaunchResult launchWorker(const WorkerConfig& config,const QString& sessionDir,const QString& blendPath,bool preserveStartup) {
    LaunchResult result;
    if(const auto issues=config.problems();!issues.isEmpty()) {result.error=issues.join('\n');return result;}
    QProcess process;
    process.setProgram(config.blenderExecutable());
    QStringList arguments;
    if(!blendPath.isEmpty())arguments<<QDir::toNativeSeparators(blendPath);
    // Interactive, normal user profile (the remesher and presets live there); a failing
    // bootstrap makes Blender exit with code 1 instead of idling without a bridge.
    arguments<<QStringLiteral("--python-exit-code")<<QStringLiteral("1")
             <<QStringLiteral("--python")<<QDir::toNativeSeparators(config.bootstrapScript);
    process.setArguments(arguments);
    process.setWorkingDirectory(QFileInfo(config.blenderExecutable()).absolutePath());
    auto environment=QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("AIRETOPO_AGENT_SESSION"),QDir::toNativeSeparators(sessionDir));
    if(blendPath.isEmpty() && !preserveStartup)environment.insert(QStringLiteral("AIRETOPO_AGENT_FRESH"),QStringLiteral("1"));
    else environment.remove(QStringLiteral("AIRETOPO_AGENT_FRESH"));
    if(!config.addonPackage.isEmpty())environment.insert(QStringLiteral("AIRETOPO_AGENT_PACKAGE"),config.addonPackage);
    else environment.remove(QStringLiteral("AIRETOPO_AGENT_PACKAGE"));
    if(!config.scriptsManifest.isEmpty())environment.insert(QStringLiteral("AIRETOPO_AGENT_SCRIPTS"),QDir::toNativeSeparators(config.scriptsManifest));
    else environment.remove(QStringLiteral("AIRETOPO_AGENT_SCRIPTS"));
    environment.insert(QStringLiteral("PYTHONUNBUFFERED"),QStringLiteral("1"));
    process.setProcessEnvironment(environment);
    const Session session(sessionDir);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.setStandardOutputFile(session.logFile());
#ifdef Q_OS_WIN
    // blender.exe is a console program: no console window, its output goes to the log.
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags&=~DWORD(CREATE_NEW_CONSOLE);
        args->flags|=CREATE_NO_WINDOW;
    });
#endif
    qint64 pid=0;
    if(!process.startDetached(&pid) || pid<=0) {
        result.error=QStringLiteral("Could not start %1: %2").arg(config.blenderExecutable(),process.errorString());
        return result;
    }
    result.pid=pid;
    return result;
}

// --- job state -----------------------------------------------------------------------
QString toString(JobState state) {
    switch(state) {
    case JobState::Launching:return QStringLiteral("launching");
    case JobState::Pending:return QStringLiteral("pending");
    case JobState::Running:return QStringLiteral("running");
    case JobState::Paused:return QStringLiteral("paused");
    case JobState::Completed:return QStringLiteral("completed");
    case JobState::Failed:return QStringLiteral("failed");
    case JobState::Dispatched:return QStringLiteral("dispatched");
    case JobState::Interrupted:return QStringLiteral("interrupted");
    }
    return QStringLiteral("pending");
}
JobState jobStateFromString(const QString& text) {
    for(auto state:{JobState::Launching,JobState::Pending,JobState::Running,JobState::Paused,JobState::Completed,
                    JobState::Failed,JobState::Dispatched,JobState::Interrupted})
        if(toString(state)==text)return state;
    if(text==QLatin1String("accepted"))return JobState::Running;
    return JobState::Pending;
}
bool isTerminal(JobState state) {
    return state==JobState::Completed || state==JobState::Failed || state==JobState::Dispatched || state==JobState::Interrupted;
}

Observation observe(const QJsonObject& sessionInfo,bool hasSession,const QJsonObject& status,bool workerAlive,double now) {
    Observation o;
    o.status=status;
    o.heartbeatAge=hasSession?qMax(0.0,now-sessionInfo.value("updated_at").toDouble()):-1;
    const QString reported=status.value("state").toString(QStringLiteral("pending"));
    if(reported==QLatin1String("completed")) {o.state=JobState::Completed;o.message=QStringLiteral("Completed");return o;}
    if(reported==QLatin1String("failed")) {
        o.state=JobState::Failed;
        o.message=status.value("error").toString(QStringLiteral("Blender reported a failure"));
        return o;
    }
    if(reported==QLatin1String("dispatched")) {o.state=JobState::Dispatched;o.message=QStringLiteral("Blender opened a dialog or modal tool; check Blender before continuing");return o;}
    if(!workerAlive) {
        o.state=JobState::Interrupted;
        o.message=QStringLiteral("Blender exited before the job finished (last state: %1)").arg(reported);
        return o;
    }
    if(!hasSession) {o.state=JobState::Launching;o.message=QStringLiteral("Starting Blender…");return o;}
    if(reported==QLatin1String("pending")) {o.state=JobState::Pending;o.message=QStringLiteral("Waiting for Blender to take the job");}
    else if(reported==QLatin1String("paused")) {o.state=JobState::Paused;o.message=QStringLiteral("Paused in Blender");}
    else {o.state=JobState::Running;o.message=QStringLiteral("Running");}
    if(o.heartbeatAge>StallSeconds) {
        o.stalled=true;
        o.message=QStringLiteral("No heartbeat for %1 s — Blender may be busy rendering").arg(qRound(o.heartbeatAge));
    }
    return o;
}
}
