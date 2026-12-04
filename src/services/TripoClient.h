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
#include <QPointer>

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
    QString modelVersion{"v3.1-20260211"};
    bool texture{true};
    QString textureQuality{"standard"}; // "standard", "detailed", "extreme"
    QString textureAlignment{"original_image"}; // "original_image", "geometry"
    bool pbr{true};
    bool quadMesh{false};
    int faceLimit{0};
    int modelSeed{-1};
    int textureSeed{-1};
};

class TripoClient : public QObject {
    Q_OBJECT

public:
    static TripoClient& instance();

    // Isolated transport for local protocol tests; never reads or writes user settings.
    TripoClient(QString apiBase,QString apiKey,int pollIntervalMs=2000,int timeoutMs=30000,QObject* parent=nullptr);
    ~TripoClient() override;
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

    QString resumeGeneration(const QString& remoteId, std::function<void(int,const QString&)> progress, std::function<void(bool,const TripoTaskResult&)> done);
    void cancelTask(const QString& taskId);

    // Low level API steps
    QNetworkReply* uploadImage(
        const QString& filePath,
        std::function<void(bool success, const QString& fileToken, const QString& error)> callback
    );

    QNetworkReply* submitTask(
        const QJsonObject& payload,
        std::function<void(bool success, const QString& taskId, const QString& error)> callback
    );

    // Credit balance (GET /account/balance). Free; called only when the user asks for it.
    QNetworkReply* fetchBalance(std::function<void(bool success, double balance, const QString& error)> callback);

    // Saves a result file (signed CDN link, no API key) to `path`.
    QNetworkReply* downloadFile(const QString& url, const QString& path, std::function<void(bool success, const QString& path, const QString& error)> callback);

    QNetworkReply* getTaskStatus(
        const QString& taskId,
        std::function<void(bool success, const TripoTaskResult& result)> callback
    );

signals:
    void configChanged();
    void taskSubmitted(const QString& localId, const QString& remoteId);

private:
    explicit TripoClient(QObject* parent = nullptr);
    struct Generation {
        TripoGenerateRequest request;
        QStringList paths,tokens;
        QString remoteId;
        int view{0}, polls{0};
        bool submitting{false};
        QPointer<QNetworkReply> reply;
        std::function<void(int,const QString&)> progress;
        std::function<void(bool,const TripoTaskResult&)> done;
    };
    void advance(const QString& id);
    void poll(const QString& id);
    void finish(const QString& id,bool success,TripoTaskResult result);
    bool m_persistSettings{true};
    int m_pollIntervalMs{2000},m_timeoutMs{30000};
    QHash<QString,std::shared_ptr<Generation>> m_generations;

    QString m_apiKey;
    QString m_apiBase{"https://openapi.tripo3d.ai/v3"};
    QString m_modelVersion{"v3.1-20260211"};
    bool m_enabled{true};
    std::unique_ptr<QNetworkAccessManager> m_net;

};

} // namespace Services
