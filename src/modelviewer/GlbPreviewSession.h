#pragma once
#include "services/GlbModelLoader.h"
#include <QFutureWatcher>
#include <QObject>
#include <QTimer>

class QNetworkAccessManager;
class QNetworkReply;

namespace ModelViewer {
// GUI-thread controller. Parsing and rendering run on a serial worker, with one pending
// frame per viewport. Orbit and resize requests are merged while the worker is busy.
class GlbPreviewSession final : public QObject {
    Q_OBJECT
public:
    explicit GlbPreviewSession(QObject* parent = nullptr);
    void setSource(const QString& source, bool reload = false);
    void request(const Services::GlbRenderOptions& options);
    const QString& source() const { return m_source; }
    const QImage& frame() const { return m_frame; }
    const QString& error() const { return m_error; }
    void setEnabled(bool enabled);

signals:
    void changed();

private:
    struct Result {
        quint64 revision{};
        std::shared_ptr<Services::GlbMesh> mesh;
        QImage image;
        QString error;
    };
    void start();
    void download(const QUrl& url);

    QFutureWatcher<Result> m_watcher;
    std::shared_ptr<Services::GlbMesh> m_mesh;
    Services::GlbRenderOptions m_options;
    QString m_source, m_error;
    QImage m_frame;
    QByteArray m_downloadBytes;
    QNetworkAccessManager* m_network{};
    QNetworkReply* m_reply{};
    quint64 m_revision{};
    bool m_dirty{false}, m_busy{false}, m_enabled{true};
};

class CanvasPreviews final : public QObject {
    Q_OBJECT
public:
    static CanvasPreviews& instance();
    GlbPreviewSession& session(quint64 nodeId);
    float turntableYaw(quint64 nodeId, bool active);
signals:
    void frameReady(quint64 nodeId);
private:
    CanvasPreviews();
    QCache<quint64, GlbPreviewSession> m_sessions{24};
    QTimer m_turntable;
    QHash<quint64, qint64> m_turntables;
};
}
