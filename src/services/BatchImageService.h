#pragma once
#include "../core/execution/ImageRequest.h"
#include "GenerationQueue.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonObject>
#include <QTimer>
#include <QSet>
#include <QPointer>
#include <QThreadPool>
#include <memory>

namespace Services {
struct BatchImageItem { QString key; int frame{0}; ImageRequest request; QString output, error; };
struct BatchImageJob {
    QString id, remoteName, title, state, error;
    QString document, originToken;
    quint64 nodeId{0};
    QDateTime created;
    QVector<BatchImageItem> items;
    QString resultFile;
    bool cancelRequested{false}, cancelAcknowledged{false};
    int failures{0};
    QDateTime nextAttempt;
    QString deviceId, deviceName, accountFingerprint;
    bool remoteOnly{false};
};
struct BatchServiceOptions {
    QString storagePath, outputDirectory;
    QUrl endpoint{"https://generativelanguage.googleapis.com/"};
    std::function<QString()> apiKey;
    GenerationQueue* historyQueue{nullptr};
    int pollIntervalMs{30000}, timeoutMs{120000};
    qint64 inlineLimit{18*1024*1024}, fileLimit{512LL*1024*1024};
};
class BatchImageService : public QObject {
    Q_OBJECT
public:
    static BatchImageService& instance();
    explicit BatchImageService(BatchServiceOptions options,QObject* parent=nullptr);
    ~BatchImageService() override;
    QString submit(const QVector<BatchImageItem>& items, const QString& title, const QString& document={}, quint64 nodeId=0, const QString& token={});
    void cancel(const QString& id);
    void refresh();
    void checkStatus(const QString& id);
    void syncActiveJobs();
    void clearFinished();
    static QString deviceId();
    static QString deviceName();
    static bool isolateDevices();
    void setDeviceSettings(const QString& name, bool isolate, bool renewId = false);
    bool canManage(const BatchImageJob& job) const;
    bool removeFinished(const QString& id);
    const QVector<BatchImageJob>& jobs() const { return m_jobs; }
    static bool terminal(const QString& state);
    static QJsonObject buildPayload(const QVector<BatchImageItem>& items,const QString& title,QString* error);
signals:
    void changed();
    void itemFinished(const QString& jobId,int frame,const QString& path,const QString& error);
    void jobFinished(const QString& jobId,bool success);
    void storageError(const QString& message);
    void syncStatus(const QString& message);
private:
    BatchImageService();
    void updatePollingTimer();
    BatchImageJob* find(const QString& id);
    bool persist();
    void load();
    void poll(const QString& id);
    struct ResponseBuffer;
    void consume(const QString& id, QJsonObject response, std::shared_ptr<ResponseBuffer> jsonl = {});
    std::shared_ptr<ResponseBuffer> bufferResponse(QNetworkReply* reply);
    void applyResults(const QString& id,const QVector<BatchImageItem>& items,const QVector<int>& delivered);
    void createRemote(const QString& id,const QString& model,const QByteArray& payload);
    void uploadRequests(const QString& id,const QString& model,const QString& path, qint64 size);
    void downloadResults(const QString& id,const QString& file);
    void fail(const QString& id,const QString& error);
    void finish(const QString& id,const QString& state,const QString& error);
    void retry(const QString& id,const QString& error);
    void sendCancel(const QString& id);
    void track(const QString& id,QNetworkReply* reply);
    bool release(const QString& id,QNetworkReply* reply);
    void stopNetwork(const QString& id);
    bool validUploadUrl(const QUrl& url) const;
    QNetworkRequest request(const QString& path) const;
    BatchServiceOptions m_options;
    QString m_path;
    QNetworkAccessManager m_network;
    QTimer m_timer;
    QSet<QString> m_busy;
    QHash<QString,QPointer<QNetworkReply>> m_replies;
    QHash<QString,QString> m_spoolPaths;
    bool m_invalidJournal{false};
    QVector<BatchImageJob> m_jobs;
    QThreadPool m_resultPool;
    bool m_syncing{false};
    void listActivePage(const QString& key, const QString& token, QSet<QString> visited);
};
}
