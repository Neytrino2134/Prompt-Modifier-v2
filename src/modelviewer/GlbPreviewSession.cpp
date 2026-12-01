#include "GlbPreviewSession.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPromise>
#include <QThreadPool>
#include <QUrl>

namespace ModelViewer {
namespace {
QThreadPool& renderer() {
    static auto* pool = [] {
        auto* pool = new QThreadPool(QCoreApplication::instance());
        pool->setMaxThreadCount(1);
        return pool;
    }();
    return *pool;
}
bool remote(const QString& source) {
    return source.startsWith("https://", Qt::CaseInsensitive) || source.startsWith("http://", Qt::CaseInsensitive);
}
}

GlbPreviewSession::GlbPreviewSession(QObject* parent) : QObject(parent) {
    connect(&m_watcher, &QFutureWatcher<Result>::finished, this, [this] {
        m_busy = false;
        auto result = m_watcher.result();
        if (result.revision == m_revision) {
            m_mesh = std::move(result.mesh);
            m_frame = std::move(result.image);
            m_error = std::move(result.error);
            emit changed();
        }
        start();
    });
}

void GlbPreviewSession::setSource(const QString& source, bool reload) {
    if (m_source == source && !reload) return;
    ++m_revision;
    if (auto* reply = std::exchange(m_reply, nullptr)) reply->abort();
    m_source = source;
    m_downloadBytes.clear();
    m_frame = {};
    m_mesh.reset();
    m_error.clear();
    m_dirty = !source.isEmpty();
    if (m_enabled && remote(source)) download(QUrl(source));
}

void GlbPreviewSession::request(const Services::GlbRenderOptions& options) {
    if (m_options != options) {
        m_options = options;
        m_dirty = true;
    }
    start();
}

void GlbPreviewSession::setEnabled(bool enabled) {
    if (m_enabled == enabled) return;
    m_enabled = enabled;
    if (enabled) start();
}

void GlbPreviewSession::start() {
    if (!m_enabled || m_busy || m_reply || !m_dirty || m_source.isEmpty() || !m_error.isEmpty()) return;
    if (!m_mesh && m_downloadBytes.isEmpty() && remote(m_source)) {
        download(QUrl(m_source));
        return;
    }
    m_dirty = false;
    m_busy = true;
    QPromise<Result> promise;
    m_watcher.setFuture(promise.future());
    renderer().start([promise = std::move(promise), revision = m_revision, source = m_source,
                      options = m_options, mesh = m_mesh, bytes = std::move(m_downloadBytes)]() mutable {
        promise.start();
        Result result;
        result.revision = revision;
        result.mesh = mesh;
        if (!result.mesh) {
            result.mesh = bytes.isEmpty()
                ? Services::GlbModelLoader::instance().loadFile(source, &result.error)
                : Services::GlbModelLoader::parseGlb(bytes, QFileInfo(QUrl(source).path()).fileName(), &result.error);
        }
        if (result.mesh) result.image = Services::GlbModelLoader::renderMesh(*result.mesh, options);
        promise.addResult(std::move(result));
        promise.finish();
    });
}

void GlbPreviewSession::download(const QUrl& url) {
    if (!m_network) m_network = new QNetworkAccessManager(this);
    QNetworkRequest request(url);
    request.setTransferTimeout(45000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto* reply = m_network->get(request);
    m_reply = reply;
    const auto receive = [this, reply] {
        if (reply != m_reply) return;
        if (reply->bytesAvailable() > Services::GlbModelLoader::maxRemoteFileBytes - m_downloadBytes.size()) {
            m_error = "GLB exceeds the 256 MiB viewer limit.";
            reply->abort();
            return;
        }
        m_downloadBytes.append(reply->readAll());
    };
    connect(reply, &QNetworkReply::readyRead, this, receive);
    connect(reply, &QNetworkReply::finished, this, [this, reply, receive] {
        reply->deleteLater();
        if (reply != m_reply) return;
        receive();
        m_reply = nullptr;
        if (m_error.isEmpty() && (reply->error() != QNetworkReply::NoError || m_downloadBytes.isEmpty()))
            m_error = reply->error() == QNetworkReply::NoError ? QString("Empty GLB response.") : reply->errorString();
        if (!m_error.isEmpty()) {
            m_downloadBytes.clear();
            emit changed();
        } else {
            start();
        }
    });
}

CanvasPreviews::CanvasPreviews() {
    m_turntable.setInterval(40);
    connect(&m_turntable,&QTimer::timeout,this,[this] {
        const auto now = QDateTime::currentMSecsSinceEpoch();
        const auto ids = m_turntables.keys();
        for (const auto id : ids) {
            if (m_turntables.value(id) + 200 < now) m_turntables.remove(id);
            else emit frameReady(id);
        }
        if (m_turntables.isEmpty()) m_turntable.stop();
    });
}

float CanvasPreviews::turntableYaw(quint64 nodeId, bool active) {
    if (!active) {
        m_turntables.remove(nodeId);
        return 0.f;
    }
    const auto now = QDateTime::currentMSecsSinceEpoch();
    m_turntables[nodeId] = now;
    if (!m_turntable.isActive()) m_turntable.start();
    return float((now / 40 * 40) % 15000) * (360.f / 15000.f);
}

CanvasPreviews& CanvasPreviews::instance() {
    static auto* previews = new CanvasPreviews;
    return *previews;
}

GlbPreviewSession& CanvasPreviews::session(quint64 nodeId) {
    if (auto* current = m_sessions.object(nodeId)) return *current;
    auto* preview = new GlbPreviewSession(this);
    connect(preview, &GlbPreviewSession::changed, this, [this, nodeId] { emit frameReady(nodeId); });
    m_sessions.insert(nodeId, preview);
    return *preview;
}
}
