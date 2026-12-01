#include "BatchImageServiceSupport.h"
#include <QSettings>
#include <QSysInfo>

namespace Services {
namespace {
QString newDeviceId() { return "dev_" + QUuid::createUuid().toString(QUuid::Id128); }
}

QString BatchImageService::deviceId() {
    QSettings settings("PromptModifier2","PromptModifierApp");
    auto id = settings.value("batch/deviceId").toString();
    if (id.isEmpty()) {
        id = newDeviceId();
        settings.setValue("batch/deviceId", id);
    }
    return id;
}

QString BatchImageService::deviceName() {
    const auto name = QSettings("PromptModifier2","PromptModifierApp").value("batch/deviceName").toString();
    return name.isEmpty() ? QSysInfo::machineHostName() : name;
}

bool BatchImageService::isolateDevices() {
    return QSettings("PromptModifier2","PromptModifierApp").value("batch/isolateDevices", true).toBool();
}

void BatchImageService::setDeviceSettings(const QString& name, bool isolate, bool renewId) {
    QSettings settings("PromptModifier2","PromptModifierApp");
    settings.setValue("batch/deviceName", name.trimmed().left(64));
    settings.setValue("batch/isolateDevices", isolate);
    if (renewId) settings.setValue("batch/deviceId", newDeviceId());
    emit changed();
}

bool BatchImageService::canManage(const BatchImageJob& job) const {
    if (!job.remoteOnly) return true;
    if (!m_options.apiKey) return false;
    const auto key = m_options.apiKey();
    return !key.isEmpty() && job.accountFingerprint == batchAccount(key) &&
           (!isolateDevices() || job.deviceId == deviceId());
}

BatchImageService &BatchImageService::instance() {
    static BatchImageService service;
    return service;
}

BatchImageService::BatchImageService() : BatchImageService(defaults()) {
    connect(&GeminiClient::instance(), &GeminiClient::apiKeyChanged, this, [this] { emit changed(); refresh(); });
}

BatchImageService::BatchImageService(BatchServiceOptions options, QObject *parent)
    : QObject(parent), m_options(std::move(options)), m_path(m_options.storagePath) {
    m_resultPool.setMaxThreadCount(1);
    load();
    connect(&m_timer, &QTimer::timeout, this, &BatchImageService::refresh);
    m_timer.setObjectName("Batch.remotePolling");
    m_timer.setInterval(std::max(1, m_options.pollIntervalMs));
    connect(this,&BatchImageService::changed,this,&BatchImageService::updatePollingTimer);
    updatePollingTimer();
    QTimer::singleShot(0, this, &BatchImageService::refresh);
}

void BatchImageService::updatePollingTimer() {
    const bool needed=std::any_of(m_jobs.begin(),m_jobs.end(),[this](const auto& job){return !terminal(job.state)&&canManage(job);});
    if(needed&&!m_timer.isActive())m_timer.start();
    else if(!needed)m_timer.stop();
}

BatchImageService::~BatchImageService() {
    m_timer.stop();
    m_resultPool.clear();
    m_resultPool.waitForDone();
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

void BatchImageService::clearFinished() {
    const auto previous = m_jobs;
    m_jobs.erase(std::remove_if(m_jobs.begin(), m_jobs.end(), [this](const auto& job) {
        return terminal(job.state) && !m_busy.contains(job.id);
    }), m_jobs.end());
    if (previous.size() == m_jobs.size()) return;
    if (!persist()) { m_jobs = previous; return; }
    emit changed();
}
} // namespace Services
