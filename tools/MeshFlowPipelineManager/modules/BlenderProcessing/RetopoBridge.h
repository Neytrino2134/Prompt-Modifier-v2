#pragma once
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <optional>

// Client side of the AI Retopo Toolkit local agent API
// (D:/Projects/AI-Retopo-Toolkit/docs/development/agent-api.md, protocol 1).
//
// MeshFlow owns the Blender worker process and the job history; Blender owns the
// asset processing. The two sides talk only through files in a private session
// directory:
//   session.json             heartbeat written by Blender every ~2 s (pid, blend, updated_at)
//   inbox/<id>.json          request, written to <id>.tmp and renamed into place
//   jobs/<id>/status.json    job snapshot written atomically by Blender
namespace MeshFlow::Blender {

inline constexpr int Protocol=1;

// Where the worker comes from. Stored in QSettings ("blender/..."), edited on the Settings page.
struct WorkerConfig {
    QString blenderPath;     // blender.exe or the Blender install folder
    QString bootstrapScript; // AI Retopo Toolkit scripts/agent/start_bridge.py
    QString addonPackage;    // optional AIRETOPO_AGENT_PACKAGE override, empty = add-on default
    QString scriptsManifest; // optional AIRETOPO_AGENT_SCRIPTS manifest
    static WorkerConfig load();
    void save() const;
    static QString defaultBlenderPath();
    static QString defaultBootstrapScript();
    // blender.exe inside a folder, or the path itself when it is a file. Empty when not found.
    QString blenderExecutable() const;
    // Human-readable problems; empty when the worker can be launched.
    QStringList problems() const;
};

// MeshFlow's asset name for a pack folder: the folder name without leading or trailing '!'
// and spaces and without the pack number in front ("07_Desert_Rocks" -> "Desert_Rocks"),
// normalized like the toolkit's core/asset_names.py (words joined by '_', each capitalized).
QString defaultAssetName(const QString& sourceDir);
QString normalizeAssetName(const QString& value);
// <source>/<safe name>.blend — where pipeline.start saves the working project.
QString workingBlendPath(const QString& sourceDir,const QString& assetName);

// The Name Index of a pack: the number its folder name starts with ("07_Desert_Rocks" -> 7),
// -1 when there is none or it does not fit the toolkit's four digits.
int packNameIndex(const QString& sourceDir);
// The working project of an existing pack: <folder>.blend, else the asset-named blend, else
// the only .blend at the pack root. Empty when there is none or the choice is ambiguous.
QString packBlendFile(const QString& sourceDir,const QString& assetName={});

QStringList importFormats(); // AUTO, GLB, FBX, OBJ, STL, USD, 3MF

// Choices of the toolkit's Start Phase 2 dialog, sent as pipeline.start "options".
// Defaults are what the dialog opens with.
struct PipelineOptions {
    QString preset=QStringLiteral("UNREAL_ZBRUSH"); // UNREAL | UNREAL_ZBRUSH
    bool skipRebake=true;                         // ZBrush preset only
    bool topologyGuardHigh=true;                  // ZBrush preset, when not skipping the rebake
    QString engine=QStringLiteral("FAB");         // FAB (Unreal) | UNITY
    QString lodPreset=QStringLiteral("standard");
    bool renderLods=true;
    bool resize=true;                             // Resize Before LODs
    double resizeHeight=3.0;                      // metres
    QString resizeMode=QStringLiteral("FIRST_FACTOR"); // FIRST_FACTOR | EACH_HEIGHT
    int nameIndex=0;
    int versionIndex=1;
    bool exportFbx=true;
    bool exportGlb=true;
    QString fbxNormalMaps=QStringLiteral("BOTH"); // OPENGL | DIRECTX | BOTH
    QString fbxSmoothing=QStringLiteral("FACE");  // FACE | EDGE | OFF
    // Processing Parameters, Renders and single-file export layouts of the dialog. Workers
    // that take them report the pipeline.start_options capability.
    bool tempCleanup=true;                        // Clean Temporary Files at End
    bool autosave=true;                           // Autosave Completed Collections
    bool looseParts=true;
    bool guardHighest=true;                       // Topology Guard on the highest LOD
    bool uvRepair=true;
    bool fixSource=true;                          // fix the source before MID
    bool resculptBlend=true;                      // Unreal Export preset only
    bool render=true;                             // Auto Render
    bool renderDimensions=true;
    bool exportGltf=true;
    QString glbMode=QStringLiteral("ASSET_POSITIONS");
    QString gltfMode=QStringLiteral("SOURCE_AND_LODS");
    bool glbEmbedTextures=true;
    bool gltfEmbedTextures=false;
    static QStringList startOptionKeys();         // wire keys of the group above
    static QStringList exportModes(const QString& engine,bool gltf);
    bool zbrush() const {return preset==QLatin1String("UNREAL_ZBRUSH");}
    QJsonObject toJson() const;                   // the wire form ("00"-style indices)
    static PipelineOptions fromJson(const QJsonObject& json);
    QStringList problems() const;
    QStringList stages() const;                   // Phase 2 passes this choice runs
    QString summary() const;                      // one line for the UI
    static PipelineOptions load();                // last choice (QSettings)
    void save() const;
};
// Pre-flight check of a pack folder before Blender is started. Mirrors the toolkit's own
// refusals (missing folder, no meshes, existing working project) so the user gets the
// message immediately; Blender checks again.
struct SourceCheck {
    QStringList errors;
    QStringList meshes;      // source meshes found (relative paths)
    QString blendPath;
    bool prepared=false;
};
SourceCheck checkSource(const QString& sourceDir,const QString& assetName,const QString& importFormat);

QString newJobId();          // 32 lowercase hex characters
bool isValidJobId(const QString& id);

// One Blender worker session directory.
class Session {
public:
    explicit Session(QString root):m_root(std::move(root)){}
    QString root() const {return m_root;}
    // session.json, if Blender has written it.
    std::optional<QJsonObject> info() const;
    // Seconds since the last heartbeat, or -1 without session.json.
    double heartbeatAge(double nowUnix) const;
    // Writes inbox/<id>.tmp and renames it to inbox/<id>.json. Returns an error text on failure.
    QString submit(const QString& jobId,const QString& action,const QJsonObject& arguments) const;
    // jobs/<id>/status.json, or {"id":id,"state":"pending"} while Blender has not taken it.
    QJsonObject status(const QString& jobId) const;
    QString logFile() const; // Blender console output of this worker
private:
    QString m_root;
};

bool processAlive(qint64 pid);
bool terminateProcess(qint64 pid);
double nowUnix();

// Starts interactive Blender with the bridge bootstrap. `blendPath` empty = fresh scene
// (AIRETOPO_AGENT_FRESH=1) for pipeline.start; otherwise Blender opens that project.
// Console output goes to Session::logFile(). Returns the pid or an error.
struct LaunchResult {qint64 pid=0;QString error;};
LaunchResult launchWorker(const WorkerConfig& config,const QString& sessionDir,const QString& blendPath,bool preserveStartup=false);
// A fresh, unique session folder under MeshFlow's local data.
QString createSessionDirectory(QString* error=nullptr);
QString dataDirectory(); // <AppLocalData>/blender

// --- Job state as MeshFlow shows it -------------------------------------------------
enum class JobState { Launching, Pending, Running, Paused, Completed, Failed, Dispatched, Interrupted };
QString toString(JobState state);
JobState jobStateFromString(const QString& text);
bool isTerminal(JobState state);

struct Observation {
    JobState state=JobState::Launching;
    bool stalled=false;        // worker alive but no heartbeat for a while (rendering can block it)
    double heartbeatAge=-1;
    QString message;           // short explanation for the UI
    QJsonObject status;        // last status.json
};
inline constexpr double StallSeconds=30;
// Pure decision: what the job is, given the files and whether the worker is still alive.
// A worker that exited before the job reached a terminal state is Interrupted — never
// completed, whatever the last snapshot said.
Observation observe(const QJsonObject& sessionInfo,bool hasSession,const QJsonObject& status,bool workerAlive,double nowUnix);
}
