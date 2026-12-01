#include "BatchImageServiceSupport.h"
#include <QJsonArray>
#include <QUrlQuery>

namespace Services {

void BatchImageService::refresh() {
    updatePollingTimer();
    if(!m_timer.isActive())return;
    if (!m_options.apiKey || m_options.apiKey().isEmpty())
        return;
    QStringList ids;
    for (const auto &j : m_jobs)
        if (!terminal(j.state) && !j.remoteName.isEmpty() &&
            (!j.nextAttempt.isValid() || j.nextAttempt <= QDateTime::currentDateTimeUtc()))
            ids << j.id;
    for (const auto &id : ids) {
        auto *j = find(id);
        if (j) checkStatus(id);
    }
}

void BatchImageService::checkStatus(const QString& id) {
    const auto* job = find(id);
    if (!job || !canManage(*job) || terminal(job->state) || m_busy.contains(id) ||
        !resource(job->remoteName, "batches") || !m_options.apiKey || m_options.apiKey().isEmpty()) return;
    if (job->cancelRequested && !job->cancelAcknowledged)
        sendCancel(id);
    else if (!job->resultFile.isEmpty() && job->state == "Retrieving results")
        downloadResults(id, job->resultFile);
    else
        poll(id);
}

void BatchImageService::syncActiveJobs() {
    if (m_syncing) return;
    const auto key = m_options.apiKey ? m_options.apiKey() : QString{};
    if (key.isEmpty()) {
        emit syncStatus("Set a Gemini API key to check server status.");
        return;
    }
    m_syncing = true;
    emit syncStatus("Checking Gemini Batch jobs…");
    refresh();
    listActivePage(key, {}, {});
}

void BatchImageService::listActivePage(const QString& key, const QString& token, QSet<QString> visited) {
    auto req = request("batches");
    auto url = req.url();
    QUrlQuery query;
    query.addQueryItem("pageSize", "100");
    if (!token.isEmpty()) query.addQueryItem("pageToken", QString::fromLatin1(QUrl::toPercentEncoding(token)));
    url.setQuery(query);
    req.setUrl(url);
    auto* reply = m_network.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, visited = std::move(visited)]() mutable {
        reply->deleteLater();
        auto finishSync = [this](const QString& text) { m_syncing = false; emit syncStatus(text); };
        if (m_options.apiKey() != key) return finishSync("Gemini API key changed. Check status again.");
        QJsonParseError parse;
        const auto document = QJsonDocument::fromJson(reply->readAll(), &parse);
        const auto body = document.object();
        if (reply->error() != QNetworkReply::NoError) return finishSync(message(reply, body));
        if (parse.error != QJsonParseError::NoError || !document.isObject())
            return finishSync("Invalid response from Gemini Batch Jobs.");
        const auto previous = m_jobs;
        const auto fingerprint = batchAccount(key);
        const auto entries = body.value("operations").toArray();
        static const QRegularExpression tag(R"(^\[(dev_[a-zA-Z0-9_-]+)\]\s*(?:\[name:([^\]]*)\]\s*)?)");
        for (const auto& value : entries) {
            const auto entry = value.toObject();
            const auto name = entry["name"].toString();
            const auto meta = entry["metadata"].toObject();
            const auto state = canonical(meta["state"].toString(entry["state"].toString()));
            if (!resource(name, "batches") || entry["done"].toBool() || state.isEmpty() || terminal(state))
                continue;
            const auto exists = std::any_of(m_jobs.cbegin(), m_jobs.cend(), [&](const auto& job) {
                return job.remoteName == name && (!job.remoteOnly || job.accountFingerprint == fingerprint);
            });
            if (exists) continue;
            BatchImageJob job;
            job.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            job.remoteName = name;
            job.title = meta["displayName"].toString(entry["displayName"].toString(name));
            const auto match = tag.match(job.title);
            if (match.hasMatch()) {
                job.deviceId = match.captured(1);
                job.deviceName = match.captured(2);
                job.title = job.title.mid(match.capturedLength());
                if (job.title.isEmpty()) job.title = name;
            }
            job.remoteOnly = true;
            job.accountFingerprint = fingerprint;
            if (!canManage(job)) continue;
            job.state = state;
            job.created = QDateTime::fromString(meta["createTime"].toString(entry["createTime"].toString()), Qt::ISODate);
            m_jobs.push_back(std::move(job));
        }
        if (previous.size() != m_jobs.size()) {
            if (!persist()) {
                m_jobs = previous;
                return finishSync("Could not save discovered Batch jobs.");
            }
            emit changed();
        }
        const auto next = body["nextPageToken"].toString();
        if (next.isEmpty()) return finishSync("Server check complete. New active jobs only.");
        if (visited.contains(next)) return finishSync("Gemini returned a repeated Batch page.");
        visited.insert(next);
        listActivePage(key, next, std::move(visited));
    });
}

void BatchImageService::poll(const QString &id) {
    auto *j = find(id);
    if (!j || !canManage(*j) || terminal(j->state) || m_busy.contains(id) || !resource(j->remoteName, "batches"))
        return;
    auto *reply = m_network.get(request(j->remoteName));
    track(id, reply);
    const auto buffer = bufferResponse(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, buffer] {
        buffer->read(reply, m_options.fileLimit);
        const QPointer<QNetworkReply> pendingReply(reply);
        m_resultPool.start([this, id, pendingReply, buffer] {
            QJsonParseError parse;
            const bool oversized = buffer->oversized;
            auto obj = oversized ? QJsonObject{} : QJsonDocument::fromJson(buffer->takeBytes(), &parse).object();
            QMetaObject::invokeMethod(this, [this, id, pendingReply, oversized, parse, obj = std::move(obj)] {
                if (!pendingReply || !release(id, pendingReply))
                    return;
                auto *reply = pendingReply.data();
                auto *job = find(id);
                if (!job || !canManage(*job) || terminal(job->state))
                    return;
                if (oversized) {
                    finish(id, "BATCH_STATE_FAILED", "Batch status response exceeds native size limit.");
                    return;
                }
                if (reply->error() != QNetworkReply::NoError) {
                    if (transient(reply))
                        retry(id, message(reply, obj));
                    else
                        finish(id, "BATCH_STATE_FAILED", message(reply, obj));
                    return;
                }
                if (parse.error != QJsonParseError::NoError || obj.isEmpty()) {
                    retry(id, "Invalid Batch status response.");
                    return;
                }
                job->failures = 0;
                job->nextAttempt = {};
                const auto meta = obj["metadata"].toObject();
                QString state = canonical(meta["state"].toString(obj["state"].toString()));
                if (obj["done"].toBool() && obj.contains("error"))
                    state =
                        obj["error"].toObject()["code"].toInt() == 1 ? "BATCH_STATE_CANCELLED" : "BATCH_STATE_FAILED";
                if (obj["done"].toBool() && !obj.contains("error"))
                    state = "BATCH_STATE_SUCCEEDED";
                if (state.isEmpty())
                    state = "BATCH_STATE_PENDING";
                job->state = state;
                job->error = obj["error"].toObject()["message"].toString();
                if (state == "BATCH_STATE_SUCCEEDED" && !job->remoteOnly) {
                    auto response = obj["response"].toObject();
                    if (response.isEmpty())
                        response = obj["output"].toObject();
                    if (response.isEmpty())
                        response = obj["dest"].toObject();
                    if (response.contains("output"))
                        response = response["output"].toObject();
                    const auto fields = response;
                    const QString file = fields["responsesFile"].toString(
                        fields["fileName"].toString(fields["responses_file"].toString()));
                    if (!file.isEmpty()) {
                        job->resultFile = file;
                        job->state = "Retrieving results";
                        persist();
                        emit changed();
                        downloadResults(id, file);
                        return;
                    }
                    job->state = "Processing results";
                    consume(id, std::move(response));
                    return;
                }
                if (terminal(state)) {
                    const auto error = job->error;
                    finish(id, state, error);
                    return;
                }
                if (job->cancelRequested)
                    job->state = "Cancel requested";
                persist();
                emit changed();
            }, Qt::QueuedConnection);
        });
    });
}

void BatchImageService::cancel(const QString &id) {
    auto *job = find(id);
    if (!job || !canManage(*job) || terminal(job->state) || job->cancelRequested ||
        job->state == "Processing results" || job->state == "Retrieving results")
        return;
    job->cancelRequested = true;
    const bool creating = job->state == "Submitting";
    job->state = "Cancel requested";
    persist();
    emit changed();
    if (job->remoteName.isEmpty()) {
        if (creating)
            return; // Wait for creation acknowledgement to cancel the actual remote job.
        stopNetwork(id);
        finish(id, "BATCH_STATE_CANCELLED", "Cancelled before submitting remote generation.");
        return;
    }
    stopNetwork(id);
    sendCancel(id);
}

void BatchImageService::sendCancel(const QString &id) {
    auto *job = find(id);
    if (!job || !canManage(*job) || terminal(job->state) || m_busy.contains(id) || !resource(job->remoteName, "batches"))
        return;
    auto *reply = m_network.post(request(job->remoteName + ":cancel"), QByteArray{});
    track(id, reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        const auto body = QJsonDocument::fromJson(reply->readAll()).object();
        if (!release(id, reply))
            return;
        auto *job = find(id);
        if (!job || !canManage(*job) || terminal(job->state))
            return;
        if (reply->error() != QNetworkReply::NoError) {
            if (transient(reply)) {
                retry(id, message(reply, body));
                return;
            }
            job->cancelAcknowledged = true;
            job->error = "Cancellation rejected: " + message(reply, body);
        } else {
            job->cancelAcknowledged = true;
            job->error.clear();
        }
        persist();
        emit changed();
        poll(id);
    });
}

} // namespace Services
