#pragma once
#include "core/ToolTypes.h"
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace MeshFlow { class ToolRegistry; }

// Marketplace Publishing stage: MeshFlow drives the FAB Publisher Assistant Chrome extension
// (D:/Projects/Fab-Publisher-Assistant-Chrome) through its local Agent Bridge:
//   MeshFlow -> HTTP 127.0.0.1:<port> (Bearer token) -> bridge -> WebSocket -> side panel -> Fab tab.
// Submit for review (market.submit_for_review) runs only after approval in MeshFlow and in the side panel.
namespace MeshFlow::Market {

struct BridgeConfig {
    QString extensionDir;   // the extension project (holds bridge/server.ts and bridge/.bridge-token)
    int port=47821;         // the bridge's default port (FPA_BRIDGE_PORT)
    QString token;          // empty: read from <extensionDir>/bridge/.bridge-token
    bool autoStart=true;    // start the bridge when none answers (needs a bridge launcher)
    bool scanPorts=true;    // also look on the last used port and 47821-47830
    static BridgeConfig defaults();
    static BridgeConfig load();
    void save() const;
    QString tokenFile() const;
    QString resolvedToken() const;
};

// Runs "npm run bridge" in the extension folder in its own console window, on config.port.
// The window stays open when MeshFlow closes.
bool startBridgeProcess(const BridgeConfig& config,bool minimized,QString* error);
// How the bridge is started when a tool finds none. The app sets it once; without one
// (tests) nothing is ever launched.
using BridgeLauncher=std::function<bool(const BridgeConfig&,QString*)>;
void setBridgeLauncher(BridgeLauncher launcher);

// One Fab "Included format" and what the pack delivers for it.
struct FormatSlot {
    QString fabName;        // "Unreal Engine" (the format name in Fab and in the extension)
    QString report;         // info JSON suffix: "ProjectInfoUE.json"
    QStringList zipSuffixes;// archive name endings: "_UE_Project.zip"
};
const QList<FormatSlot>& formatSlots();
QString outputFolder(const QString& packRoot);   // <pack>/Output

// The Output archives that belong to one Fab format, newest first (renamed copies included).
QStringList formatArchives(const QString& packRoot,const QString& format);
// Local view of <pack>/Output: archives, info JSON per format, media gallery images.
QJsonObject inspectOutput(const QString& packRoot);

// Blocking HTTP client of the bridge; used from tool worker threads.
class BridgeClient {
public:
    explicit BridgeClient(BridgeConfig config);
    // Finds the bridge the side panel is connected to: the configured port, the last used one,
    // then 47821-47830. When none answers and autoStart is on, starts one and waits for it
    // and, briefly, for the side panel. Returns false when no bridge answers.
    bool connect(QString* error,QStringList* notes=nullptr);
    bool started() const {return m_started;}   // this connect() launched the bridge
    int port() const {return m_port;}
    bool panelConnected() const {return m_panelConnected;}
    QJsonObject status() const {return m_status;}   // fab_get_status result
    // Runs a bridge tool and waits for its operation (polling, honouring cancel).
    // Returns the bridge outcome {success,operationId,status,result,error}.
    QJsonObject execute(const QString& tool,const QJsonObject& arguments,const std::atomic_bool* cancel,QString* error,int timeoutMs=600000);
private:
    bool find(QString* error,QStringList* notes);
    QJsonObject request(const QByteArray& method,const QString& path,const QJsonObject& body,int timeoutMs,QString* error,int port=-1) const;
    QJsonObject probe(int port,int timeoutMs,QString* error) const;
    BridgeConfig m_config;
    QString m_token;
    int m_port=-1;
    bool m_panelConnected=false;
    bool m_started=false;
    QJsonObject m_status;
};

// Uploading a pack to Fab runs in sub-steps (new listing, main information, media, one step per format).
// Their state lives in <pack>/Marketplace/FabUpload.json: the listing id and each step's status, so a run
// resumes where it stopped and never creates a second listing by accident.
struct UploadStep {
    QString id;        // "create", "info", "thumbnail", "gallery", "format_ue", ...
    int stage=0;       // 1 listing, 2 main information, 3 images, 4 formats
    QString title;
    QString format;    // Fab format name for stage 4
    bool available=false;   // implemented in this MeshFlow build
};
const QList<UploadStep>& uploadSteps();
QString uploadStatePath(const QString& packRoot);
// The listing data of the pack (product manifest of the extension): <pack>/Marketplace/FabListing.json.
QString listingDataPath(const QString& packRoot);
// The 3D preview of the Media gallery: the one .glb in the Motion gallery folder (if Motion made it),
// else in the Photoshop folder <pack>/MediaGallery/FAB (Motion does not make GLBs), otherwise the first
// asset of <pack>/!Unreal/GLB. Empty when the pack has none (or several in the chosen folder).
QString previewModel(const QString& packRoot);
// Unique assets of the pack from its reports (UE project info, else the final Blend report); 0 unknown.
int packAssetCount(const QString& packRoot);
// Where the pack's Fab gallery images are. MeshFlow Motion renders into <pack>/Output/MediaGallery/FAB
// and leaves gallery.manifest.json there once the set is written; without it the gallery is the
// Photoshop export in <pack>/MediaGallery/FAB.
struct GalleryFolder {
    QString path;
    bool motion=false;
};
GalleryFolder fabGallery(const QString& packRoot);
// The first asset a Photoshop gallery page shows, 0 for pages every pack has. The templates are laid
// out for 20 assets: a multi-view sheet holds several (the x6 in its name), a render page two.
int pageFirstAsset(const QString& fileName);
// Root images of fabGallery(): {folder, source ("motion"|"photoshop"), thumbnails[], gallery[] in
// numeric order, model, assets, skipped[] (Photoshop pages made only for assets the pack does not
// have; a Motion gallery holds only pages of this pack)}.
QJsonObject mediaPlan(const QString& packRoot);
// Arguments of the bridge's fab_upload_media for a mediaPlan(); kind is thumbnail or gallery.
QJsonObject mediaArguments(const QJsonObject& plan,const QString& kind,bool replace);
// From <pack>/Output/*ProjectInfoUE.json: {versionTitle, engineVersions[], targetPlatforms[]} for Fab's project version.
QJsonObject unrealProjectVersion(const QString& packRoot);
// The Output archives a format upload step offers (Blender: the Lowpoly archive only).
QStringList uploadArchives(const QString& packRoot,const QString& stepId);
QJsonObject loadUploadState(const QString& packRoot);
bool saveUploadState(const QString& packRoot,const QJsonObject& state,QString* error);
// Returns the state with steps.<step> = {status, message, at}.
QJsonObject withUploadStep(QJsonObject state,const QString& step,const QString& status,const QString& message);

// True for the Fab listing editor path "/portal/listings/<id>/edit" (and its sub-pages).
bool isListingEditor(const QString& path);
QString listingId(const QString& path);

void registerTools(ToolRegistry& registry);
}
