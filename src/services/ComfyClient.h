#pragma once
#include "../core/execution/ImageRequest.h"
#include "../core/assets/AssetStore.h"
#include <QObject>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QTimer>
#include <QSet>
#include <QHash>
#include <QUrl>
#include <functional>

namespace Services {
struct ComfyOptions {
    QUrl endpoint{"http://127.0.0.1:8188/"};
    QString journalPath, outputDirectory;
    int pollIntervalMs{1500}, timeoutMs{30000};
};
struct ComfyArtifact {QString nodeId;int imageIndex{0};AssetRef asset;QJsonObject serverDescriptor;};
struct ComfyJob {
    QString id, state, error;
    QJsonObject graph;
    QStringList selectedOutputNodes, files;
    QVector<ComfyArtifact> artifacts;
    QJsonObject origin;
    bool cancelAcknowledged{false};
};
class ComfyClient : public QObject {
    Q_OBJECT
public:
    using JsonDone=std::function<void(bool,const QJsonObject&,const QString&)>;
    explicit ComfyClient(ComfyOptions options,QObject* parent=nullptr);
    void inspect(JsonDone done);
    void objectInfo(JsonDone done);
    using UploadDone=std::function<void(bool,const QString&,const QString&)>;
    std::function<void()> uploadImage(const QByteArray& original,const QString& fileName,const QString& mime,UploadDone done);
    QString submit(const QJsonObject& graph,const QStringList& outputNodes,QString* error=nullptr,const QJsonObject& origin={});
    bool cancel(const QString& id);
    bool resume(const QString& id);
    const QHash<QString,ComfyJob>& jobs() const {return m_jobs;}
signals:
    void jobChanged(const QString& id,const QString& state);
    void jobFinished(const QString& id,bool success,const QStringList& paths,const QString& error);
    void storageError(const QString& error);
    void cancellationRejected(const QString& id,const QString& reason);
private:
    using ReplyDone=std::function<void(bool,const QByteArray&,int,const QString&)>;
    void request(const QString& path,const QByteArray* body,ReplyDone done);
    void poll(const QString& id);
    void retrieve(const QString& id,const QJsonObject& outputs);
    void finish(const QString& id,const QString& state,const QString& error={});
    bool persist();
    void load();
    ComfyOptions m_options;
    QNetworkAccessManager m_network;
    QTimer m_timer;
    QHash<QString,ComfyJob> m_jobs;
    QSet<QString> m_busy,m_cancelling;
    QHash<QString,int> m_failures;
    bool m_cancelAvailable{false};
    bool m_journalUsable{true};
};
}
