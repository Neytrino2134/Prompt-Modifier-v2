#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <functional>
#include <memory>
#include <QHash>
#include <QTimer>

namespace Services {

struct TripoTaskOutput {
    QString modelUrl;         // GLB model download URL
    QString baseModelUrl;     // OBJ / untextured base mesh URL
    QString renderedImageUrl; // Turntable rendered image preview URL
    QString thumbnailUrl;     // Thumbnail image URL
};

struct TripoTaskResult {
    QString taskId;
    QString status; // "queued", "running", "success", "failed", "cancelled"
    int progress{0};
    TripoTaskOutput output;
    QString errorMessage;
};

struct TripoGenerateRequest {
    QString mode{"multiview_to_3d"}; // "image_to_3d" or "multiview_to_3d"
    QString frontImagePath;
    QString leftImagePath;
    QString backImagePath;
    QString rightImagePath;
    QString prompt;
    QString modelVersion{"v2.5-20250123"};
    bool texture{true};
    QString textureQuality{"standard"}; // "standard", "detailed", "extreme"
    QString textureAlignment{"original_image"}; // "original_image", "geometry"
    bool pbr{true};
    bool quadMesh{false};
    int faceLimit{0};
    int modelSeed{0};
    int textureSeed{0};
};

class TripoClient : public QObject {
    Q_OBJECT

public:
    static TripoClient& instance();

    void setApiKey(const QString& apiKey);
    QString getApiKey() const;
    bool hasApiKey() const;

    void setApiBase(const QString& base);
    QString getApiBase() const;

    void setModelVersion(const QString& version);
    QString getModelVersion() const;

    bool isEnabled() const;
    void setEnabled(bool enabled);

    // Serialization & Payload Builders (matching React tripoService.ts)
    static QJsonObject buildImageToModelPayload(const QString& fileToken, const TripoGenerateRequest& req);
    static QJsonObject buildMultiviewPayload(const QStringList& fileTokens, const TripoGenerateRequest& req);
    static TripoTaskResult parseTaskResponse(const QJsonObject& json, QString* error = nullptr);

    // High level workflow:
    // Uploads views -> Submits task -> Polls progress -> returns result
    QString startGeneration(
        const TripoGenerateRequest& req,
        std::function<void(int progress, const QString& statusMsg)> progressCb,
        std::function<void(bool success, const TripoTaskResult& result)> doneCb
    );

    void cancelTask(const QString& taskId);

    // Low level API steps
    void uploadImage(
        const QString& filePath,
        std::function<void(bool success, const QString& fileToken, const QString& error)> callback
    );

    void submitTask(
        const QJsonObject& payload,
        std::function<void(bool success, const QString& taskId, const QString& error)> callback
    );

    void getTaskStatus(
        const QString& taskId,
        std::function<void(bool success, const TripoTaskResult& result)> callback
    );

signals:
    void configChanged();

private:
    explicit TripoClient(QObject* parent = nullptr);
    ~TripoClient() override = default;

    void pollTask(
        const QString& taskId,
        int attempt,
        std::function<void(int progress, const QString& statusMsg)> progressCb,
        std::function<void(bool success, const TripoTaskResult& result)> doneCb
    );

    QString m_apiKey;
    QString m_apiBase{"https://api.tripo3d.ai/v2/openapi"};
    QString m_modelVersion{"v2.5-20250123"};
    bool m_enabled{true};
    std::unique_ptr<QNetworkAccessManager> m_net;
    QHash<QString, bool> m_activeTasks;
};

} // namespace Services
