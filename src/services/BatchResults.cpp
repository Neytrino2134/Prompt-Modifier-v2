#include "BatchImageServiceSupport.h"
#include "NotificationEvents.h"
#include <QThreadPool>
#include <QJsonArray>
#include <memory>

namespace Services {

void BatchImageService::finish(const QString &id, const QString &state, const QString &error) {
    if (auto *job = find(id)) {
        job->state = state;
        job->error = error;
        Notifications::post("Batch API: "+job->title+(error.isEmpty()?" вЂ” Р·Р°РІРµСЂС€РµРЅРѕ":" вЂ” "+error),error.isEmpty()?"success":"error",{},true);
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
        // A result file can hold hundreds of megabytes of base64: parse it off the GUI thread.
        m_busy.insert(id);
        const QPointer<BatchImageService> self(this);
        QThreadPool::globalInstance()->start([self, id, bytes] {
            auto results = std::make_shared<QJsonArray>();
            bool valid = true;
            for (const auto &line : bytes.split('\n')) {
                if (line.trimmed().isEmpty())
                    continue;
                const auto doc = QJsonDocument::fromJson(line);
                if (!doc.isObject()) {
                    valid = false;
                    break;
                }
                results->append(doc.object());
            }
            if (!self)
                return;
            QMetaObject::invokeMethod(self.data(), [self, id, results, valid] {
                if (!self)
                    return;
                self->m_busy.remove(id);
                if (!valid)
                    self->finish(id, "BATCH_STATE_FAILED", "Invalid JSONL result.");
                else
                    self->consume(id, {{"inlinedResponses", *results}});
            }, Qt::QueuedConnection);
        });
    });
}

namespace {
// Heavy part of a finished batch: decoding every returned image and writing it to disk. Runs on a worker thread.
struct ProcessedBatch {QVector<BatchImageItem> items;QVector<int> delivered;};
ProcessedBatch processResults(const QJsonObject &response, QVector<BatchImageItem> items, const QString &outputDirectory) {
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
    QDir().mkpath(outputDirectory);
    ProcessedBatch out;
    for (int i = 0; i < items.size(); ++i) {
        auto &item = items[i];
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
                    const QString path = outputDirectory + "/batch_" +
                                         QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
                    if (ImageProcessing::saveResult(image, item.request, path, &item.error))
                        item.output = path;
                }
        if (item.output.isEmpty() && item.error.isEmpty())
            item.error = "Batch response has no image for key " + item.key;
        out.delivered.push_back(i);
    }
    out.items = std::move(items);
    return out;
}
} // namespace

void BatchImageService::consume(const QString &id, const QJsonObject &response) {
    auto *job = find(id);
    if (!job)
        return;
    // The job stays "busy" while the worker decodes and saves, so polling cannot consume it twice.
    m_busy.insert(id);
    const QPointer<BatchImageService> self(this);
    const auto items = job->items;
    const auto directory = m_options.outputDirectory;
    QThreadPool::globalInstance()->start([self, id, response, items, directory] {
        auto processed = std::make_shared<ProcessedBatch>(processResults(response, items, directory));
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self, id, processed] {
            if (!self)
                return;
            self->m_busy.remove(id);
            self->applyResults(id, processed->items, processed->delivered);
        }, Qt::QueuedConnection);
    });
}

void BatchImageService::applyResults(const QString &id, const QVector<BatchImageItem> &items, const QVector<int> &delivered) {
    auto *job = find(id);
    if (!job)
        return;
    QVector<BatchImageItem> delivering;
    if (items.size() == job->items.size())
        for (const int i : delivered) {
            job->items[i] = items[i];
            delivering.push_back(items[i]);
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
    for (const auto &item : delivering) {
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

