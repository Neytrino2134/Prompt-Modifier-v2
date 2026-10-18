#include "BatchImageServiceSupport.h"
#include "NotificationEvents.h"

namespace Services {

void BatchImageService::finish(const QString &id, const QString &state, const QString &error) {
    if (auto *job = find(id)) {
        job->state = state;
        job->error = error;
        Notifications::post("Batch API: "+job->title+(error.isEmpty()?" — завершено":" — "+error),error.isEmpty()?"success":"error",{},true);
        persist();
        emit changed();
        QTimer::singleShot(0, this,
                           [this, id, ok = state == "BATCH_STATE_SUCCEEDED"] { emit jobFinished(id, ok); });
    }
}

void BatchImageService::fail(const QString &id, const QString &error) {
    finish(id, "Submission failed", error);
}

void BatchImageService::downloadResults(const QString &id, const QString &file) {
    if (!resource(file, "files")) {
        finish(id, "BATCH_STATE_FAILED", "Invalid batch result file identifier.");
        return;
    }
    if (m_busy.contains(id))
        return;
    auto req = request(file);
    req.setUrl(m_options.endpoint.resolved(QUrl("download/v1beta/" + file + ":download?alt=media")));
    auto *reply = m_network.get(req);
    track(id, reply);
    reply->setReadBufferSize(m_options.fileLimit + 1);
    connect(reply, &QNetworkReply::downloadProgress, this, [this, reply](qint64 received, qint64 total) {
        if (received > m_options.fileLimit || total > m_options.fileLimit) {
            reply->setProperty("oversized", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        const auto bytes = reply->readAll();
        if (!release(id, reply))
            return;
        if (reply->property("oversized").toBool() || bytes.size() > m_options.fileLimit) {
            finish(id, "BATCH_STATE_FAILED", "Batch result file exceeds native size limit.");
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            if (transient(reply))
                retry(id, message(reply));
            else
                finish(id, "BATCH_STATE_FAILED", message(reply));
            return;
        }
        QJsonArray results;
        for (const auto &line : bytes.split('\n')) {
            if (line.trimmed().isEmpty())
                continue;
            const auto doc = QJsonDocument::fromJson(line);
            if (!doc.isObject()) {
                finish(id, "BATCH_STATE_FAILED", "Invalid JSONL result.");
                return;
            }
            results.append(doc.object());
        }
        consume(id, {{"inlinedResponses", results}});
    });
}

void BatchImageService::consume(const QString &id, const QJsonObject &response) {
    auto *job = find(id);
    if (!job)
        return;
    QJsonArray results = response["inlinedResponses"].toArray();
    if (response["inlinedResponses"].isObject())
        results = response["inlinedResponses"].toObject()["inlinedResponses"].toArray();
    QHash<QString, QJsonObject> keyed;
    QSet<QString> duplicates;
    bool hasKeys = false;
    for (const auto &v : results) {
        const auto row = v.toObject();
        const auto key = row["key"].toString(row["metadata"].toObject()["key"].toString());
        if (!key.isEmpty()) {
            hasKeys = true;
            if (keyed.contains(key))
                duplicates.insert(key);
            else
                keyed.insert(key, row);
        }
    }
    QDir().mkpath(m_options.outputDirectory);
    QVector<BatchImageItem> delivered;
    for (int i = 0; i < job->items.size(); ++i) {
        auto &item = job->items[i];
        if (!item.output.isEmpty())
            continue;
        const auto result =
            hasKeys ? keyed.value(item.key) : (i < results.size() ? results[i].toObject() : QJsonObject{});
        item.error = duplicates.contains(item.key) ? "Duplicate result key: " + item.key
                                                   : result["error"].toObject()["message"].toString();
        if (item.error.isEmpty() && result.contains("code") && result.contains("message"))
            item.error = result["message"].toString();
        auto output = result["response"].toObject();
        if (output.isEmpty() && result.contains("candidates"))
            output = result;
        if (item.error.isEmpty())
            for (const auto &candidate : output["candidates"].toArray())
                for (const auto &p : candidate.toObject()["content"].toObject()["parts"].toArray()) {
                    const auto part = p.toObject();
                    const auto data = part.contains("inlineData") ? part["inlineData"].toObject()
                                                                  : part["inline_data"].toObject();
                    QImage image =
                        QImage::fromData(QByteArray::fromBase64(data["data"].toString().toLatin1()));
                    if (image.isNull() || !item.output.isEmpty())
                        continue;
                    const QString path = m_options.outputDirectory + "/batch_" +
                                         QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
                    if (ImageProcessing::saveResult(image, item.request, path, &item.error))
                        item.output = path;
                }
        if (item.output.isEmpty() && item.error.isEmpty())
            item.error = "Batch response has no image for key " + item.key;
        delivered.push_back(item);
    }
    int failed = 0;
    for (const auto &item : job->items)
        if (item.output.isEmpty())
            ++failed;
    const auto title = job->title, owner = job->document + ":" + QString::number(job->nodeId),
               token = job->originToken;
    job->state = failed ? "BATCH_STATE_FAILED" : "BATCH_STATE_SUCCEEDED";
    job->error = failed ? QString("%1 of %2 frames failed; successful results are retained.")
                              .arg(failed)
                              .arg(job->items.size())
                        : QString{};
    persist();
    emit changed();
    for (const auto &item : delivered) {
        if (!item.output.isEmpty() && m_options.historyQueue) {
            GenerationTask t;
            t.node = title;
            t.model = item.request.model;
            t.prompt = item.request.prompt;
            t.kind = "Batch result";
            t.provider = item.request.provider;
            t.requestSnapshot = item.request.recipe();
            t.owner = owner;
            t.frame = item.frame;
            t.generationToken = token;
            const auto path = item.output;
            m_options.historyQueue->enqueue(t, [path](auto done) {
                done(true, path, {});
                return GenerationQueue::Cancel{};
            });
        }
        emit itemFinished(id, item.frame, item.output, item.error);
    }
    Notifications::post(QString("Batch API завершён: %1 · ошибок: %2").arg(title).arg(failed),failed?"warning":"success",{},true);
    emit jobFinished(id, failed == 0);
}

} // namespace Services
