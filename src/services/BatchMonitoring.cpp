#include "BatchImageServiceSupport.h"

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
        if (!j || m_busy.contains(id))
            continue;
        if (j->cancelRequested && !j->cancelAcknowledged)
            sendCancel(id);
        else if (!j->resultFile.isEmpty() && j->state == "Retrieving results")
            downloadResults(id, j->resultFile);
        else
            poll(id);
    }
}

void BatchImageService::poll(const QString &id) {
    auto *j = find(id);
    if (!j || terminal(j->state) || m_busy.contains(id) || !resource(j->remoteName, "batches"))
        return;
    auto *reply = m_network.get(request(j->remoteName));
    track(id, reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        QJsonParseError parse;
        const auto obj = QJsonDocument::fromJson(reply->readAll(), &parse).object();
        if (!release(id, reply))
            return;
        auto *job = find(id);
        if (!job || terminal(job->state))
            return;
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
        if (state == "BATCH_STATE_SUCCEEDED") {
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
            consume(id, response);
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
    });
}

void BatchImageService::cancel(const QString &id) {
    auto *job = find(id);
    if (!job || terminal(job->state) || job->cancelRequested)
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
    if (!job || terminal(job->state) || m_busy.contains(id) || !resource(job->remoteName, "batches"))
        return;
    auto *reply = m_network.post(request(job->remoteName + ":cancel"), QByteArray{});
    track(id, reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        const auto body = QJsonDocument::fromJson(reply->readAll()).object();
        if (!release(id, reply))
            return;
        auto *job = find(id);
        if (!job || terminal(job->state))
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
