#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QHash>
#include <QElapsedTimer>
#include <functional>
#include <memory>

namespace Services {

// Hy3D on Tencent LLM Service TokenHub: plain REST, Bearer API key, JSON in snake_case.
// submit -> id -> query until completed -> GLB url. There is no cancel endpoint.
struct TokenHub3DRequest {
    QString model{"hy-3d-3.6"};
    QString imagePath;            // one image, or empty for text input
    QString prompt;               // text input; never sent together with an image
    QString generateType{"Normal"}; // "Normal" (textured) or "Geometry" (white model)
    int faceCount{0};             // 0: server default (2M)
    bool faceStrict{false};
    QString style;                // text input only
    bool enablePbr{false};
    bool seamless{false};
    QString textureResolution;    // "2k", "4k", "8k"; empty: server default (4k)
    bool bakeLighting{false};
};

struct TokenHub3DResult {
    QString taskId;
    QString status; // queued, in_progress, completed, failed; locally also cancelled, interrupted
    QString requestId;
    QString modelUrl;   // GLB
    QString previewUrl; // preview_image_url of the GLB item
    QString errorMessage;
};

class TokenHub3DClient : public QObject {
    Q_OBJECT

public:
    static TokenHub3DClient &instance();
    ~TokenHub3DClient() override;

    void setApiKey(const QString &apiKey);
    QString getApiKey() const { return m_apiKey; }
    bool hasApiKey() const { return !m_apiKey.isEmpty(); }

    void setRegion(const QString &regionId);
    QString getRegion() const { return m_region; }
    QString apiBase(bool backup = false) const;

    // Request bodies and response parsing (pure; no network).
    static QJsonObject buildSubmitPayload(const TokenHub3DRequest &req, const QByteArray &imageBase64);
    static TokenHub3DResult parseJob(const QJsonObject &json);
    // Readable text for a failed call: HTTP status, TokenHub code and message, request id.
    static QString describeFailure(int httpStatus, const QByteArray &body, const QString &networkError);

    // Reads, checks and if needed shrinks/re-encodes the image so its base64 fits the 6 MB limit.
    static bool encodeImage(const QString &path, QByteArray *base64, QString *error);

    QString startGeneration(const TokenHub3DRequest &req,
                            std::function<void(int progress, const QString &status)> progress,
                            std::function<void(bool success, const TokenHub3DResult &result)> done);
    QString resumeGeneration(const QString &remoteId, const QString &model,
                             std::function<void(int progress, const QString &status)> progress,
                             std::function<void(bool success, const TokenHub3DResult &result)> done);
    // Stops local monitoring only: TokenHub has no cancel API, the task keeps running and is billed.
    void cancelTask(const QString &id);

    // Free check: query with an id that does not exist. 401/403 means a bad key or wrong region.
    void verifyKey(const QString &apiKey, const QString &regionId,
                   std::function<void(bool ok, const QString &message)> done);

signals:
    void configChanged();
    void taskSubmitted(const QString &localId, const QString &remoteId);

private:
    explicit TokenHub3DClient(QObject *parent = nullptr);
    struct Generation {
        TokenHub3DRequest request;
        QString remoteId;
        bool submitting{false};
        bool backupHost{false};
        int submitAttempts{0};
        int queryErrors{0};
        QElapsedTimer clock;
        QPointer<QNetworkReply> reply;
        std::function<void(int, const QString &)> progress;
        std::function<void(bool, const TokenHub3DResult &)> done;
    };
    QNetworkReply *post(const QString &base, const QString &path, const QJsonObject &body, const QString &key);
    void submit(const QString &id, const QByteArray &imageBase64);
    void poll(const QString &id, int delayMs);
    void finish(const QString &id, bool success, TokenHub3DResult result);

    QHash<QString, std::shared_ptr<Generation>> m_generations;
    QString m_apiKey;
    QString m_region;
    std::unique_ptr<QNetworkAccessManager> m_net;
};

} // namespace Services
