#include "BatchImageServiceSupport.h"

namespace Services {
namespace {
QString remoteTitle(const BatchImageJob& job) {
    auto deviceName = job.deviceName;
    deviceName.replace('[', '(').replace(']', ')').replace('\n', ' ').replace('\r', ' ');
    return QString("[%1] [name:%2] %3").arg(job.deviceId, deviceName, job.title);
}
}

bool BatchImageService::validUploadUrl(const QUrl &url) const {
    if (!url.userInfo().isEmpty() || url.hasFragment())
        return false;
    if (m_options.endpoint.scheme() == "https" &&
        m_options.endpoint.host() == "generativelanguage.googleapis.com")
        return url.scheme() == "https" && url.host().endsWith(".googleapis.com") &&
               (url.port() == -1 || url.port() == 443);
    return url.scheme() == m_options.endpoint.scheme() && url.host() == m_options.endpoint.host() &&
           url.port() == m_options.endpoint.port();
}

QJsonObject BatchImageService::buildPayload(const QVector<BatchImageItem> &items, const QString &title,
                                            QString *error) {
    if (error)
        error->clear();
    if (items.isEmpty()) {
        if (error)
            *error = "Batch is empty.";
        return {};
    }
    QJsonArray requests;
    QSet<QString> keys;
    QSet<int> frames;
    const QString model = items.first().request.model;
    for (const auto &item : items) {
        if (item.key.isEmpty() || keys.contains(item.key) || frames.contains(item.frame) || item.frame < 0 ||
            item.frame > 1023 || item.request.model != model) {
            if (error)
                *error = "Batch needs unique keys and frames, and one model.";
            return {};
        }
        keys.insert(item.key);
        frames.insert(item.frame);
        QString message;
        const auto payload = GeminiClient::buildImagePayload(item.request, &message);
        if (!message.isEmpty()) {
            if (error)
                *error = message;
            return {};
        }
        requests.append(QJsonObject{{"request", payload}, {"metadata", QJsonObject{{"key", item.key}}}});
    }
    return {{"batch",
             QJsonObject{{"displayName", title},
                         {"inputConfig", QJsonObject{{"requests", QJsonObject{{"requests", requests}}}}}}}};
}

QString BatchImageService::submit(const QVector<BatchImageItem> &items, const QString &title,
                                  const QString &document, quint64 nodeId, const QString &token) {
    QString error;
    BatchImageJob job;
    job.title = title;
    job.deviceId = deviceId();
    job.deviceName = deviceName();
    const auto payload = buildPayload(items, remoteTitle(job), &error);
    if (!m_options.apiKey || m_options.apiKey().isEmpty())
        error = "Gemini API key is required.";
    if (!items.isEmpty() &&
        !QRegularExpression("^[a-zA-Z0-9._-]+$").match(items.first().request.model).hasMatch())
        error = "Invalid model identifier.";
    job.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    job.created = QDateTime::currentDateTimeUtc();
    job.items = items;
    for (auto &item : job.items) {
        item.output.clear();
        item.error.clear();
        item.request.frame = item.frame;
    }
    job.document = document;
    job.nodeId = nodeId;
    job.originToken = token;
    job.state = error.isEmpty() ? "Submitting" : "Submission failed";
    job.error = error;
    m_jobs.push_back(job);
    if (!persist()) {
        auto *saved = find(job.id);
        saved->state = "Submission failed";
        saved->error = "Batch journal is not writable; remote generation was not submitted.";
        QTimer::singleShot(0, this, [this, id = job.id] { emit jobFinished(id, false); });
        emit changed();
        return job.id;
    }
    emit changed();
    if (!error.isEmpty()) {
        QTimer::singleShot(0, this, [this, id = job.id] { emit jobFinished(id, false); });
        return job.id;
    }
    const auto model = items.first().request.model;
    if (QJsonDocument(payload).toJson(QJsonDocument::Compact).size() > m_options.inlineLimit)
        uploadRequests(job.id, model,
                       payload["batch"]
                           .toObject()["inputConfig"]
                           .toObject()["requests"]
                           .toObject()["requests"]
                           .toArray());
    else
        createRemote(job.id, model, payload);
    return job.id;
}

void BatchImageService::retry(const QString &id, const QString &error) {
    if (auto *job = find(id)) {
        job->error = error;
        job->failures = std::min(job->failures + 1, 6);
        job->nextAttempt = QDateTime::currentDateTimeUtc().addMSecs(
            std::min(300000, m_options.pollIntervalMs * (1 << job->failures)));
        persist();
        emit changed();
    }
}

void BatchImageService::createRemote(const QString &id, const QString &model, const QJsonObject &payload) {
    auto *reply = m_network.post(request("models/" + model + ":batchGenerateContent"),
                                 QJsonDocument(payload).toJson(QJsonDocument::Compact));
    track(id, reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        const auto bytes = reply->readAll();
        const auto body = QJsonDocument::fromJson(bytes).object();
        if (!release(id, reply))
            return;
        auto *job = find(id);
        if (!job)
            return;
        if (reply->error() != QNetworkReply::NoError || !resource(body["name"].toString(), "batches")) {
            // A dropped acknowledgement may already correspond to a paid remote job. Never repeat POST
            // automatically.
            finish(id,
                   (transient(reply) || reply->error() == QNetworkReply::NoError) ? "Interrupted"
                                                                                  : "Submission failed",
                   (reply->error() == QNetworkReply::NoError
                        ? QString("Invalid Batch creation acknowledgement.")
                        : message(reply, body)) +
                       " Submission was not repeated; remote acknowledgement is unavailable.");
            return;
        }
        job->remoteName = body["name"].toString();
        job->state = job->cancelRequested ? "Cancel requested" : "BATCH_STATE_PENDING";
        persist();
        emit changed();
        const auto *latest = find(id);
        if (!latest || terminal(latest->state))
            return;
        if (latest->cancelRequested)
            sendCancel(id);
        else
            poll(id);
    });
}

void BatchImageService::uploadRequests(const QString &id, const QString &model, const QJsonArray &requests) {
    auto *job = find(id);
    if (!job)
        return;
    const QString title = remoteTitle(*job);
    const QString dir = QFileInfo(m_path).absolutePath() + "/batch-inputs";
    QDir().mkpath(dir);
    const QString path = dir + "/" + id + ".jsonl";
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly)) {
        fail(id, output.errorString());
        return;
    }
    for (const auto &item : requests) {
        const auto o = item.toObject();
        const auto bytes =
            QJsonDocument(QJsonObject{{"key", o["metadata"].toObject()["key"]}, {"request", o["request"]}})
                .toJson(QJsonDocument::Compact) +
            "\n";
        if (output.write(bytes) != bytes.size()) {
            fail(id, output.errorString());
            return;
        }
    }
    if (!output.commit()) {
        fail(id, output.errorString());
        return;
    }
    const qint64 size = QFileInfo(path).size();
    if (size > m_options.fileLimit) {
        QFile::remove(path);
        fail(id, "Batch file exceeds the native limit; split the generation into smaller groups.");
        return;
    }
    m_spoolPaths[id] = path;
    job->state = "Uploading requests";
    persist();
    emit changed();
    auto req = request("files");
    req.setUrl(m_options.endpoint.resolved(QUrl("upload/v1beta/files")));
    req.setRawHeader("X-Goog-Upload-Protocol", "resumable");
    req.setRawHeader("X-Goog-Upload-Command", "start");
    req.setRawHeader("X-Goog-Upload-Header-Content-Length", QByteArray::number(size));
    req.setRawHeader("X-Goog-Upload-Header-Content-Type", "application/jsonl");
    auto *start =
        m_network.post(req, QJsonDocument(QJsonObject{{"file", QJsonObject{{"display_name", title}}}})
                                .toJson(QJsonDocument::Compact));
    track(id, start);
    connect(start, &QNetworkReply::finished, this, [this, start, id, model, path, size, title] {
        const QUrl url(QString::fromUtf8(start->rawHeader("X-Goog-Upload-URL")));
        if (!release(id, start)) {
            QFile::remove(path);
            m_spoolPaths.remove(id);
            return;
        }
        if (start->error() != QNetworkReply::NoError || !validUploadUrl(url)) {
            QFile::remove(path);
            m_spoolPaths.remove(id);
            fail(id, "Cannot start batch file upload; invalid session or network error.");
            return;
        }
        auto *file = new QFile(path);
        if (!file->open(QIODevice::ReadOnly)) {
            auto error = file->errorString();
            delete file;
            QFile::remove(path);
            m_spoolPaths.remove(id);
            fail(id, error);
            return;
        }
        QNetworkRequest req(url);
        req.setTransferTimeout(m_options.timeoutMs);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
        req.setRawHeader("X-Goog-Upload-Offset", "0");
        req.setRawHeader("X-Goog-Upload-Command", "upload, finalize");
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/jsonl");
        req.setHeader(QNetworkRequest::ContentLengthHeader, size);
        auto *upload = m_network.post(req, file);
        file->setParent(upload);
        track(id, upload);
        connect(upload, &QNetworkReply::finished, this, [this, upload, id, model, path, title, file] {
            const auto body = QJsonDocument::fromJson(upload->readAll()).object();
            const auto name = body["file"].toObject()["name"].toString();
            file->close();
            QFile::remove(path);
            m_spoolPaths.remove(id);
            if (!release(id, upload))
                return;
            if (upload->error() != QNetworkReply::NoError || !resource(name, "files")) {
                fail(id, "Batch upload failed: " + message(upload, body));
                return;
            }
            if (auto *job = find(id); !job || terminal(job->state))
                return;
            createRemote(id, model,
                         {{"batch", QJsonObject{{"displayName", title},
                                                {"inputConfig", QJsonObject{{"fileName", name}}}}}});
        });
    });
}

} // namespace Services
