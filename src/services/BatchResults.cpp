#include "BatchImageServiceSupport.h"
#include "NotificationEvents.h"
#include <QThreadPool>
#include <QJsonArray>
#include <QByteArrayView>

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
    const auto buffer = bufferResponse(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, buffer] {
        if (!release(id, reply))
            return;
        buffer->read(reply, m_options.fileLimit);
        if (buffer->oversized) {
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
        consume(id, {}, buffer);
    });
}

std::shared_ptr<BatchImageService::ResponseBuffer> BatchImageService::bufferResponse(QNetworkReply* reply) {
    auto buffer = std::make_shared<ResponseBuffer>();
    reply->setReadBufferSize(qMin(m_options.fileLimit + 1, qint64(2 * 1024 * 1024)));
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, buffer] {
        buffer->read(reply, m_options.fileLimit);
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, reply, buffer](qint64, qint64 total) {
        if (total > m_options.fileLimit && !buffer->oversized) {
            buffer->oversized = true;
            reply->abort();
        }
    });
    return buffer;
}

namespace {
// Heavy part of a finished batch: decoding every returned image and writing it to disk. Runs on a worker thread.
struct ProcessedBatch {QVector<BatchImageItem> items;QVector<int> delivered;};
ProcessedBatch processResults(const QJsonArray& results, QVector<BatchImageItem> items, const QString& outputDirectory) {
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
        if (item.error.isEmpty()) {
            for (const auto &candidate : output["candidates"].toArray()) {
                for (const auto &p : candidate.toObject()["content"].toObject()["parts"].toArray()) {
                    const auto part = p.toObject();
                    const auto data = part.contains("inlineData") ? part["inlineData"].toObject()
                                                                  : part["inline_data"].toObject();
                    const auto encoded = data["data"].toString();
                    if (encoded.isEmpty()) continue;
                    const QImage image = QImage::fromData(QByteArray::fromBase64(encoded.toLatin1()));
                    if (image.isNull()) continue;
                    const QString path = outputDirectory + "/batch_" +
                                         QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
                    if (ImageProcessing::saveResult(image, item.request, path, &item.error)) {
                        item.output = path;
                        item.error.clear();
                        break;
                    }
                }
                if (!item.output.isEmpty()) break;
            }
        }
        if (item.output.isEmpty() && item.error.isEmpty())
            item.error = "Batch response has no image for key " + item.key;
        out.delivered.push_back(i);
    }
    out.items = std::move(items);
    return out;
}
} // namespace

void BatchImageService::consume(const QString &id, QJsonObject response, std::shared_ptr<ResponseBuffer> jsonl) {
    auto *job = find(id);
    if (!job)
        return;
    m_busy.insert(id);
    job->state = "Processing results";
    const auto items = job->items;
    const auto directory = m_options.outputDirectory;
    emit changed();
    m_resultPool.start([this, id, response = std::move(response), jsonl = std::move(jsonl), items, directory]() mutable {
        QJsonArray results;
        bool valid = true;
        if (!jsonl) {
            auto inlineResponses = response.take("inlinedResponses");
            if (inlineResponses.isObject()) inlineResponses = inlineResponses.toObject()["inlinedResponses"];
            results = inlineResponses.toArray();
        } else {
            const auto bytes = jsonl->takeBytes();
            QByteArrayView remaining(bytes);
            while (!remaining.empty()) {
                const auto end = remaining.indexOf('\n');
                const auto line = (end < 0 ? remaining : remaining.first(end)).trimmed();
                remaining = end < 0 ? QByteArrayView{} : remaining.sliced(end + 1);
                if (line.empty()) continue;
                const auto doc = QJsonDocument::fromJson(QByteArray::fromRawData(line.data(), line.size()));
                if (!doc.isObject()) {
                    valid = false;
                    break;
                }
                results.append(doc.object());
            }
        }
        auto processed = valid ? processResults(results, items, directory) : ProcessedBatch{};
        QMetaObject::invokeMethod(this, [this, id, valid, processed = std::move(processed)] {
            m_busy.remove(id);
            if (valid)
                applyResults(id, processed.items, processed.delivered);
            else
                finish(id, "BATCH_STATE_FAILED", "Invalid JSONL result.");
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
    QVector<GenerationTask> history;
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
            t.output = item.output;
            history.push_back(std::move(t));
        }
    }
    emit changed();
    if (m_options.historyQueue) m_options.historyQueue->recordCompleted(std::move(history));
    for (const auto &item : delivering) emit itemFinished(id, item.frame, item.output, item.error);
    Notifications::post(QString("Batch API завершён: %1 · ошибок: %2").arg(title).arg(failed),failed?"warning":"success",{},true);
    emit jobFinished(id, failed == 0);
}
} // namespace Services

