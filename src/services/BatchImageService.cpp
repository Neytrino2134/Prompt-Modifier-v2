#include "BatchImageServiceSupport.h"

namespace Services {

BatchImageService &BatchImageService::instance() {
    static BatchImageService service;
    return service;
}

BatchImageService::BatchImageService() : BatchImageService(defaults()) {
    connect(&GeminiClient::instance(), &GeminiClient::apiKeyChanged, this, [this] { refresh(); });
}

BatchImageService::BatchImageService(BatchServiceOptions options, QObject *parent)
    : QObject(parent), m_options(std::move(options)), m_path(m_options.storagePath) {
    load();
    connect(&m_timer, &QTimer::timeout, this, &BatchImageService::refresh);
    m_timer.setObjectName("Batch.remotePolling");
    m_timer.setInterval(std::max(1, m_options.pollIntervalMs));
    connect(this,&BatchImageService::changed,this,&BatchImageService::updatePollingTimer);
    updatePollingTimer();
    QTimer::singleShot(0, this, &BatchImageService::refresh);
}

void BatchImageService::updatePollingTimer() {
    const bool needed=std::any_of(m_jobs.begin(),m_jobs.end(),[](const auto& job){return !terminal(job.state);});
    if(needed&&!m_timer.isActive())m_timer.start();
    else if(!needed)m_timer.stop();
}

BatchImageService::~BatchImageService() {
    m_timer.stop();
    for (const auto &reply : m_replies)
        if (reply) {
            reply->disconnect(this);
            for (auto *file : reply->findChildren<QFile *>())
                file->close();
            reply->abort();
        }
    for (const auto &path : m_spoolPaths)
        QFile::remove(path);
}

bool BatchImageService::terminal(const QString &state) {
    const auto s = canonical(state);
    return s == "BATCH_STATE_SUCCEEDED" || s == "BATCH_STATE_FAILED" || s == "BATCH_STATE_CANCELLED" ||
           s == "BATCH_STATE_EXPIRED" || s == "Interrupted" || s == "Submission failed";
}

BatchImageJob *BatchImageService::find(const QString &id) {
    for (auto &j : m_jobs)
        if (j.id == id)
            return &j;
    return nullptr;
}

QNetworkRequest BatchImageService::request(const QString &path) const {
    QNetworkRequest r(m_options.endpoint.resolved(QUrl("v1beta/" + path)));
    r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    r.setRawHeader("x-goog-api-key", m_options.apiKey ? m_options.apiKey().toUtf8() : QByteArray{});
    r.setTransferTimeout(m_options.timeoutMs);
    return r;
}

void BatchImageService::track(const QString &id, QNetworkReply *reply) {
    m_busy.insert(id);
    m_replies[id] = reply;
}

bool BatchImageService::release(const QString &id, QNetworkReply *reply) {
    reply->deleteLater();
    if (m_replies.value(id) != reply)
        return false;
    m_replies.remove(id);
    m_busy.remove(id);
    return true;
}

void BatchImageService::stopNetwork(const QString &id) {
    const auto reply = m_replies.take(id);
    m_busy.remove(id);
    if (reply)
        reply->abort();
}

bool BatchImageService::removeFinished(const QString& id) {
    for(int i=0;i<m_jobs.size();++i)if(m_jobs[i].id==id){
        if(!terminal(m_jobs[i].state)||m_busy.contains(id))return false;
        auto previous=m_jobs;m_jobs.removeAt(i);
        if(!persist()){m_jobs=previous;return false;}emit changed();return true;
    }return false;
}
} // namespace Services
