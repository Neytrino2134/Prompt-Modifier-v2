#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <functional>
#include <vector>

namespace Services {

// One request shape for every 3D provider. Fields a provider does not know are ignored by it.
struct ThreeDRequest {
    QString mode{"multiview_to_3d"}; // "image_to_3d", "multiview_to_3d" or "text_to_3d"
    QString frontImagePath;
    QString leftImagePath;
    QString backImagePath;
    QString rightImagePath;
    QString prompt;
    QString model;     // provider model id; empty: the provider default
    bool texture{true};
    bool pbr{true};
    int faceLimit{0};  // 0: provider decides
    // Provider-specific options.
    // Tripo: texture_quality, texture_alignment, quad, model_seed, texture_seed.
    // Hy3D: face_strict, style, seamless, tex_res, bake_lighting.
    QVariantMap options;
};

struct ThreeDResult {
    QString taskId; // remote task id
    QString status;
    int progress{0};
    QString modelUrl;  // GLB
    QString renderUrl; // preview image
    QString errorMessage;
};

struct ThreeDModel {
    QString id;
    QString label;
    QString badge;
};

// What the node shows for a provider and model.
struct ThreeDCapabilities {
    bool textInput{false};
    bool imageInput{true};
    bool multiviewInput{false};
    bool textureToggle{true};     // textured or geometry-only
    bool pbr{false};
    bool quad{false};
    int minFaces{0};
    int maxFaces{0};
    int maxQuadFaces{0};
    bool faceStrict{false};
    QStringList textureQualities; // Tripo: standard, detailed, extreme
    QStringList textureResolutions; // Hy3D: 2k, 4k, 8k
    QStringList styles;           // text input only
    bool seamless{false};
    bool bakeLighting{false};
    bool balance{false};          // provider can report a credit balance
    bool remoteCancel{false};     // false: stopping only stops watching, the task is still billed
    int creditsTextured{0};       // per one-image task; 0: unknown
    int creditsGeometry{0};
    double usdPerCredit{0.0};
};

class ThreeDProvider : public QObject {
    Q_OBJECT

public:
    using Progress = std::function<void(int progress, const QString &status)>;
    using Done = std::function<void(bool success, const ThreeDResult &result)>;

    using QObject::QObject;
    ~ThreeDProvider() override = default;

    virtual QString id() const = 0;
    virtual QString displayName() const = 0;
    virtual bool isEnabled() const { return true; }
    virtual bool hasCredentials() const = 0;
    // Text for the node when the provider is off or has no key.
    virtual QString credentialsError() const = 0;
    // Identifies the server a remote task id belongs to (batch checkpoints).
    virtual QString endpoint() const = 0;

    virtual std::vector<ThreeDModel> models() const = 0;
    virtual QString defaultModel() const = 0;
    virtual QString normalizeModel(const QString &id) const = 0;
    virtual ThreeDCapabilities capabilities(const QString &model) const = 0;
    // Most tasks the provider runs at once (batch queues).
    virtual int maxParallelTasks() const { return 2; }

    // Returns a local job id for cancelTask().
    virtual QString startGeneration(const ThreeDRequest &request, Progress progress, Done done) = 0;
    virtual QString resumeGeneration(const QString &remoteId, const QString &model, Progress progress, Done done) = 0;
    // Accepts a local job id or a remote task id. Unknown ids are ignored.
    virtual void cancelTask(const QString &id) = 0;

signals:
    void taskSubmitted(const QString &localId, const QString &remoteId);
};

namespace ThreeDProviders {
inline constexpr const char *kDefault = "tripo";
// Unknown or empty ids (old projects) mean Tripo.
QString normalizeId(const QString &id);
ThreeDProvider &get(const QString &id);
QStringList ids();
// Stops a local job on whichever provider runs it.
void cancel(const QString &id);
} // namespace ThreeDProviders

} // namespace Services
