#pragma once
#include "GeminiClient.h"
#include <QTimer>
#include <QSet>

namespace Services {
struct BatchImageItem { QString key; int frame{0}; ImageRequest request; QString output, error; };
struct BatchImageJob {
    QString id, remoteName, title, state, error;
    QString document, originToken;
    quint64 nodeId{0};
    QDateTime created;
    QVector<BatchImageItem> items;
};
class BatchImageService : public QObject {
    Q_OBJECT
public:
    static BatchImageService& instance();
    QString submit(const QVector<BatchImageItem>& items, const QString& title, const QString& document={}, quint64 nodeId=0, const QString& token={});
    void cancel(const QString& id);
    void refresh();
    const QVector<BatchImageJob>& jobs() const { return m_jobs; }
    static bool terminal(const QString& state);
    static QJsonObject buildPayload(const QVector<BatchImageItem>& items,const QString& title,QString* error);
signals:
    void changed();
    void itemFinished(const QString& jobId,int frame,const QString& path,const QString& error);
    void jobFinished(const QString& jobId,bool success);
private:
    BatchImageService();
    BatchImageJob* find(const QString& id);
    void persist();
    void load();
    void poll(const QString& id);
    void consume(const QString& id,const QJsonObject& response);
    void createRemote(const QString& id,const QString& model,const QJsonObject& payload);
    void uploadRequests(const QString& id,const QString& model,const QJsonArray& requests);
    void downloadResults(const QString& id,const QString& file);
    void fail(const QString& id,const QString& error);
    QNetworkRequest request(const QString& path) const;
    QString m_path;
    QNetworkAccessManager m_network;
    QTimer m_timer;
    QSet<QString> m_busy;
    QVector<BatchImageJob> m_jobs;
};
}
