#pragma once
#include "core/ToolTypes.h"
#include "core/ToolTypes.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace MeshFlow { class ToolRegistry; }

// Unreal Integration stage: MeshFlow drives the MESHFLOW Asset Pack Pipeline Unreal plugin
// (AssetPackPipeline, Fab delivery host UE 5.8: D:/UnrealProjects/FAB_Projects_5_8) through Unreal MCP:
//   MeshFlow -> HTTP JSON-RPC 127.0.0.1:8008/mcp -> call_tool(asset_pack_pipeline.mcp_tools.AssetPackTools, ...)
// UE workflow: plan_ue_workflow / start_ue_workflow / workflow_status / cancel_ue_workflow.
// UEFN Source: plan_uefn_export / start_uefn_export on the UE side; the plugin drives UEFN on port 8001.
// UEFN uses one reusable hub project (MeshFlow_AssetPack): before each export MeshFlow backs it up and
// removes the previous pack's folders and demo actors through UEFN MCP.
namespace MeshFlow::Unreal {

constexpr const char* kToolset="asset_pack_pipeline.mcp_tools.AssetPackTools";
QString defaultHubProject();               // D:/Documents/Fortnite Projects/MeshFlow_AssetPack/MeshFlow_AssetPack.uefnproject
// Content folders of a UEFN project that are not template folders: Pack_* folders and anything else.
QStringList hubPackFolders(const QString& projectFile,QStringList* other=nullptr);

// Connection and the Quick Start defaults (QSettings "unreal/").
struct UnrealConfig {
    int uePort=8008;           // UE 5.8 Fab delivery host
    int uefnPort=8001;
    QString uefnProject;       // UEFN hub (.uefnproject) re-used for every pack's UEFN Source
    // Quick Start options (plan_ue_workflow keys)
    QString format=QStringLiteral("FBX");       // FBX | GLB
    QString variants=QStringLiteral("both");    // both | LOD | Nanite
    QStringList images{"overview","MID"};       // overview MID LOW LODS selected
    int lod=0;                                  // index for "selected"
    QStringList viewModes{"wireframe","collision_pawn"};
    QStringList diagnosticTargets{"overview"};  // overview MID LOW
    bool finalize=true;                         // separate verified UE project + ZIP + PNG + ProjectInfoUE
    bool smartNormals=true;
    // Video · Turntable 360° (plugin start_turntables): one MP4 per model and variant, rendered
    // after a passed UE workflow next to its ZIP. On by default.
    bool video=true;
    QStringList videoVariants{"MID"};           // MID (Nanite) and/or LOW (LOD0)
    QString videoAspect=QStringLiteral("16:9"); // 16:9 | 1:1
    QString videoResolution=QStringLiteral("1K");// 1K | 2K | 4K
    int videoFps=60;                            // 12..60
    int videoSeconds=5;                         // 2..30
    QString videoDirection=QStringLiteral("counterclockwise"); // counterclockwise | clockwise
    QString ffmpeg;                             // ffmpeg.exe with libx264; empty: found automatically
    // The ffmpeg MeshFlow passes: the setting, else ffmpeg on PATH, else a known local build.
    QString resolvedFfmpeg() const;
    QJsonObject videoOptions() const;
    static UnrealConfig load();
    void save() const;
    // plan_ue_workflow options for a pack and an operation (prepare | render | delivery).
    QJsonObject ueOptions(const QString& packRoot,const QString& operation) const;
    QJsonObject uefnOptions(const QString& packRoot) const;
};

// Minimal blocking MCP (streamable HTTP) client for tool worker threads.
class McpClient {
public:
    explicit McpClient(int port);
    int port() const {return m_port;}
    bool initialize(QString* error,int timeoutMs=8000);
    QJsonObject request(const QString& method,const QJsonObject& params,int timeoutMs,QString* error);
    // call_tool of the Unreal toolset registry; returns the tool's JSON (parsed returnValue).
    QJsonValue callTool(const QString& toolset,const QString& tool,const QJsonObject& arguments,int timeoutMs,QString* error);
    QJsonValue pipeline(const QString& tool,const QJsonObject& arguments,int timeoutMs,QString* error) {return callTool(QString::fromLatin1(kToolset),tool,arguments,timeoutMs,error);}
private:
    int m_port;
    int m_sequence=0;
    QByteArray m_session;
};

// Local view of <pack>/!Unreal/FinalProject: newest Unreal and UEFN exports with their files.
QJsonObject inspectExports(const QString& packRoot);
// The textures of the pack's assets as the Unreal importer finds them: <pack>/!Unreal/
// MeshInfo.json, else T_<asset>_<map>.png in FBX/Textures. BaseColor and a normal map are
// required; ORM and EmissionStrength are optional.
// {mesh_info, assets: [{asset, base_color, normal_dx, normal_gl, orm, emission}],
//  totals: {assets, base_color, normal, normal_dx, normal_gl, orm, emission}, other_files}
QJsonObject textureStatus(const QString& packRoot);
// True for terminal workflow states.
bool isFinished(const QString& status);
// The progress of a workflow_status record: "Step 2/9 · Asset renders · LOD · 15/20 images"
// with the task list. Plugins without a "progress" field give an empty one.
ToolProgress workflowProgress(const QJsonObject& status);
// What a finished workflow reports as not critical.
QStringList workflowWarnings(const QJsonObject& status);

void registerTools(ToolRegistry& registry);
}
