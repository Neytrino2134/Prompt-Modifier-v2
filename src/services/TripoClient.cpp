#include "TripoClient.h"
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QUrl>
#include <QUuid>
#include <QPointer>

namespace Services {

static const char* KEY_TRIPO_ENABLED = "settings_tripo_enabled";
static const char* KEY_TRIPO_API_KEY = "settings_tripo_api_key";
static const char* KEY_TRIPO_MODEL_VERSION = "settings_tripo_model_version";

TripoClient& TripoClient::instance() {
    static TripoClient client;
    return client;
}

TripoClient::TripoClient(QObject* parent)
    : QObject(parent), m_net(std::make_unique<QNetworkAccessManager>(this)) {
    QSettings s;
    m_apiKey = s.value(KEY_TRIPO_API_KEY, "").toString().trimmed();
    if (m_apiKey.isEmpty()) {
        m_apiKey = qEnvironmentVariable("TRIPO_API_KEY").trimmed();
    }
    m_enabled = s.value(KEY_TRIPO_ENABLED, true).toBool();
    m_modelVersion = s.value(KEY_TRIPO_MODEL_VERSION, "v2.5-20250123").toString().trimmed();
}

void TripoClient::setApiKey(const QString& apiKey) {
    m_apiKey = apiKey.trimmed();
    QSettings s;
    s.setValue(KEY_TRIPO_API_KEY, m_apiKey);
    emit configChanged();
}

QString TripoClient::getApiKey() const {
    return m_apiKey;
}

bool TripoClient::hasApiKey() const {
    return !m_apiKey.isEmpty();
}

void TripoClient::setApiBase(const QString& base) {
    m_apiBase = base.trimmed();
    emit configChanged();
}

QString TripoClient::getApiBase() const {
    return m_apiBase;
}

void TripoClient::setModelVersion(const QString& version) {
    m_modelVersion = version.trimmed();
    QSettings s;
    s.setValue(KEY_TRIPO_MODEL_VERSION, m_modelVersion);
    emit configChanged();
}

QString TripoClient::getModelVersion() const {
    return m_modelVersion;
}

bool TripoClient::isEnabled() const {
    return m_enabled;
}

void TripoClient::setEnabled(bool enabled) {
    m_enabled = enabled;
    QSettings s;
    s.setValue(KEY_TRIPO_ENABLED, m_enabled);
    emit configChanged();
}

QJsonObject TripoClient::buildImageToModelPayload(const QString& fileToken, const TripoGenerateRequest& req) {
    QJsonObject root;
    root["type"] = "image_to_model";

    QJsonObject fileObj;
    fileObj["type"] = "image";
    fileObj["file_token"] = fileToken;
    root["file"] = fileObj;

    root["texture"] = req.texture;
    root["texture_quality"] = req.textureQuality.isEmpty() ? "standard" : req.textureQuality;
    root["texture_alignment"] = req.textureAlignment.isEmpty() ? "original_image" : req.textureAlignment;
    root["pbr"] = req.pbr;
    root["model_version"] = req.modelVersion.isEmpty() ? "v2.5-20250123" : req.modelVersion;

    if (req.quadMesh) root["quad"] = true;
    if (req.faceLimit > 0) root["face_limit"] = req.faceLimit;
    if (req.modelSeed > 0) root["model_seed"] = req.modelSeed;
    if (req.textureSeed > 0) root["texture_seed"] = req.textureSeed;
    if (!req.prompt.trimmed().isEmpty()) root["prompt"] = req.prompt.trimmed();

    return root;
}

QJsonObject TripoClient::buildMultiviewPayload(const QStringList& fileTokens, const TripoGenerateRequest& req) {
    QJsonObject root;
    root["type"] = "multiview_to_model";

    QJsonArray filesArray;
    for (const QString& token : fileTokens) {
        QJsonObject fileObj;
        fileObj["type"] = "image";
        if (!token.isEmpty()) {
            fileObj["file_token"] = token;
        }
        filesArray.append(fileObj);
    }
    root["files"] = filesArray;

    root["texture"] = req.texture;
    root["texture_quality"] = req.textureQuality.isEmpty() ? "standard" : req.textureQuality;
    root["texture_alignment"] = req.textureAlignment.isEmpty() ? "original_image" : req.textureAlignment;
    root["pbr"] = req.pbr;
    root["model_version"] = req.modelVersion.isEmpty() ? "v2.5-20250123" : req.modelVersion;

    if (req.quadMesh) root["quad"] = true;
    if (req.faceLimit > 0) root["face_limit"] = req.faceLimit;
    if (req.modelSeed > 0) root["model_seed"] = req.modelSeed;
    if (req.textureSeed > 0) root["texture_seed"] = req.textureSeed;
    if (!req.prompt.trimmed().isEmpty()) root["prompt"] = req.prompt.trimmed();

    return root;
}

TripoTaskResult TripoClient::parseTaskResponse(const QJsonObject& json, QString* error) {
    TripoTaskResult res;
    const int code = json.value("code").toInt(0);
    if (code != 0) {
        res.status = "failed";
        res.errorMessage = json.value("message").toString("Tripo error code " + QString::number(code));
        if (error) *error = res.errorMessage;
        return res;
    }

    const QJsonObject data = json.value("data").toObject();
    res.taskId = data.value("task_id").toString();
    if (res.taskId.isEmpty()) res.taskId = data.value("taskId").toString();
    res.status = data.value("status").toString().toLower();
    res.progress = data.value("progress").toInt(0);

    QJsonObject outputObj = data.value("output").toObject();
    if (outputObj.isEmpty()) outputObj = data.value("result").toObject();

    res.output.modelUrl = outputObj.value("model").toString();
    res.output.baseModelUrl = outputObj.value("base_model").toString();
    res.output.renderedImageUrl = outputObj.value("rendered_image").toString();
    res.output.thumbnailUrl = outputObj.value("thumbnail").toString();

    if (data.contains("error")) {
        const QJsonValue errVal = data.value("error");
        if (errVal.isObject()) {
            res.errorMessage = errVal.toObject().value("message").toString();
        } else if (errVal.isString()) {
            res.errorMessage = errVal.toString();
        }
    }

    return res;
}

void TripoClient::uploadImage(
    const QString& filePath,
    std::function<void(bool success, const QString& fileToken, const QString& error)> callback
) {
    if (filePath.isEmpty() || !QFile::exists(filePath)) {
        if (callback) callback(false, "", "Input image file does not exist: " + filePath);
        return;
    }

    auto* multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart imagePart;
    QFileInfo fi(filePath);
    imagePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                        QVariant(QString("form-data; name=\"file\"; filename=\"%1\"").arg(fi.fileName())));
    imagePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant("image/png"));

    auto* file = new QFile(filePath, multiPart);
    if (!file->open(QIODevice::ReadOnly)) {
        delete multiPart;
        if (callback) callback(false, "", "Cannot open file for reading: " + filePath);
        return;
    }
    imagePart.setBodyDevice(file);
    multiPart->append(imagePart);

    QNetworkRequest request(QUrl(m_apiBase + "/upload"));
    request.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());

    QNetworkReply* reply = m_net->post(request, multiPart);
    multiPart->setParent(reply);

    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            if (callback) callback(false, "", reply->errorString());
            return;
        }

        const QByteArray responseData = reply->readAll();
        QJsonParseError parseErr;
        const QJsonDocument doc = QJsonDocument::fromJson(responseData, &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
            if (callback) callback(false, "", "Failed to parse upload JSON response");
            return;
        }

        const QJsonObject root = doc.object();
        const int code = root.value("code").toInt(0);
        if (code != 0) {
            if (callback) callback(false, "", root.value("message").toString("Upload failed"));
            return;
        }

        const QJsonObject data = root.value("data").toObject();
        QString token = data.value("image_token").toString();
        if (token.isEmpty()) token = data.value("file_token").toString();

        if (token.isEmpty()) {
            if (callback) callback(false, "", "Upload succeeded but no file_token was returned");
            return;
        }

        if (callback) callback(true, token, "");
    });
}

void TripoClient::submitTask(
    const QJsonObject& payload,
    std::function<void(bool success, const QString& taskId, const QString& error)> callback
) {
    QNetworkRequest request(QUrl(m_apiBase + "/task"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());

    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    QNetworkReply* reply = m_net->post(request, body);

    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            if (callback) callback(false, "", reply->errorString());
            return;
        }

        const QByteArray responseData = reply->readAll();
        QJsonParseError parseErr;
        const QJsonDocument doc = QJsonDocument::fromJson(responseData, &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
            if (callback) callback(false, "", "Failed to parse task creation response");
            return;
        }

        const QJsonObject root = doc.object();
        QString err;
        const TripoTaskResult res = parseTaskResponse(root, &err);
        if (!err.isEmpty() || res.taskId.isEmpty()) {
            if (callback) callback(false, "", err.isEmpty() ? "No taskId returned" : err);
            return;
        }

        if (callback) callback(true, res.taskId, "");
    });
}

void TripoClient::getTaskStatus(
    const QString& taskId,
    std::function<void(bool success, const TripoTaskResult& result)> callback
) {
    QNetworkRequest request(QUrl(m_apiBase + "/task/" + taskId));
    request.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());

    QNetworkReply* reply = m_net->get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            TripoTaskResult errResult;
            errResult.status = "failed";
            errResult.errorMessage = reply->errorString();
            if (callback) callback(false, errResult);
            return;
        }

        const QByteArray responseData = reply->readAll();
        const QJsonDocument doc = QJsonDocument::fromJson(responseData);
        if (!doc.isObject()) {
            TripoTaskResult errResult;
            errResult.status = "failed";
            errResult.errorMessage = "Malformed task status response";
            if (callback) callback(false, errResult);
            return;
        }

        QString err;
        const TripoTaskResult res = parseTaskResponse(doc.object(), &err);
        if (!err.isEmpty()) {
            if (callback) callback(false, res);
            return;
        }

        if (callback) callback(true, res);
    });
}

QString TripoClient::startGeneration(
    const TripoGenerateRequest& req,
    std::function<void(int progress, const QString& statusMsg)> progressCb,
    std::function<void(bool success, const TripoTaskResult& result)> doneCb
) {
    if (!hasApiKey()) {
        TripoTaskResult res;
        res.status = "failed";
        res.errorMessage = "Tripo API Key is missing. Please configure it in Settings.";
        if (doneCb) doneCb(false, res);
        return "";
    }

    if (progressCb) progressCb(5, "Preparing image views...");

    // Step 1: Upload Front view
    uploadImage(req.frontImagePath, [this, req, progressCb, doneCb](bool frontOk, const QString& frontToken, const QString& frontErr) {
        if (!frontOk) {
            TripoTaskResult res;
            res.status = "failed";
            res.errorMessage = "Failed to upload front image: " + frontErr;
            if (doneCb) doneCb(false, res);
            return;
        }

        if (req.mode == "image_to_3d") {
            if (progressCb) progressCb(25, "Submitting Image to 3D task...");
            const QJsonObject payload = buildImageToModelPayload(frontToken, req);
            submitTask(payload, [this, progressCb, doneCb](bool submitOk, const QString& taskId, const QString& submitErr) {
                if (!submitOk) {
                    TripoTaskResult res;
                    res.status = "failed";
                    res.errorMessage = "Task submission failed: " + submitErr;
                    if (doneCb) doneCb(false, res);
                    return;
                }
                m_activeTasks[taskId] = true;
                if (progressCb) progressCb(35, "Task queued on Tripo cloud (" + taskId + ")...");
                pollTask(taskId, 0, progressCb, doneCb);
            });
        } else {
            // Multiview mode: optional left, back, right views
            QStringList tokens = { frontToken, "", "", "" };
            auto checkNextAndSubmit = [this, req, tokens, progressCb, doneCb](QStringList finalTokens) mutable {
                if (progressCb) progressCb(25, "Submitting Multiview to 3D task...");
                const QJsonObject payload = buildMultiviewPayload(finalTokens, req);
                submitTask(payload, [this, progressCb, doneCb](bool submitOk, const QString& taskId, const QString& submitErr) {
                    if (!submitOk) {
                        TripoTaskResult res;
                        res.status = "failed";
                        res.errorMessage = "Task submission failed: " + submitErr;
                        if (doneCb) doneCb(false, res);
                        return;
                    }
                    m_activeTasks[taskId] = true;
                    if (progressCb) progressCb(35, "Task queued on Tripo cloud (" + taskId + ")...");
                    pollTask(taskId, 0, progressCb, doneCb);
                });
            };

            // If additional views exist, upload them; otherwise submit with front only
            if (!req.leftImagePath.isEmpty() && QFile::exists(req.leftImagePath)) {
                uploadImage(req.leftImagePath, [checkNextAndSubmit, tokens](bool ok, const QString& tok, const QString&) mutable {
                    if (ok) tokens[1] = tok;
                    checkNextAndSubmit(tokens);
                });
            } else {
                checkNextAndSubmit(tokens);
            }
        }
    });

    return "tripo_submitting";
}

void TripoClient::pollTask(
    const QString& taskId,
    int attempt,
    std::function<void(int progress, const QString& statusMsg)> progressCb,
    std::function<void(bool success, const TripoTaskResult& result)> doneCb
) {
    if (!m_activeTasks.value(taskId, false)) {
        TripoTaskResult res;
        res.taskId = taskId;
        res.status = "cancelled";
        res.errorMessage = "Generation was cancelled";
        if (doneCb) doneCb(false, res);
        return;
    }

    if (attempt > 300) { // Max 10 minutes polling
        m_activeTasks.remove(taskId);
        TripoTaskResult res;
        res.taskId = taskId;
        res.status = "failed";
        res.errorMessage = "Generation timed out after 10 minutes";
        if (doneCb) doneCb(false, res);
        return;
    }

    QPointer<TripoClient> guard(this);
    QTimer::singleShot(2000, this, [guard, taskId, attempt, progressCb, doneCb]() {
        if (!guard || !guard->m_activeTasks.value(taskId, false)) return;

        guard->getTaskStatus(taskId, [guard, taskId, attempt, progressCb, doneCb](bool ok, const TripoTaskResult& res) {
            if (!guard || !guard->m_activeTasks.value(taskId, false)) return;

            if (!ok) {
                // Network glitch or retry
                guard->pollTask(taskId, attempt + 1, progressCb, doneCb);
                return;
            }

            if (res.status == "success") {
                guard->m_activeTasks.remove(taskId);
                if (progressCb) progressCb(100, "3D Mesh generated successfully!");
                if (doneCb) doneCb(true, res);
                return;
            }

            if (res.status == "failed" || res.status == "cancelled") {
                guard->m_activeTasks.remove(taskId);
                if (doneCb) doneCb(false, res);
                return;
            }

            // Still running or queued
            const int progress = std::clamp(res.progress, 10, 99);
            const QString msg = QString("Generating 3D model (%1% complete)...").arg(progress);
            if (progressCb) progressCb(progress, msg);

            guard->pollTask(taskId, attempt + 1, progressCb, doneCb);
        });
    });
}

void TripoClient::cancelTask(const QString& taskId) {
    if (m_activeTasks.contains(taskId)) {
        m_activeTasks[taskId] = false;
        m_activeTasks.remove(taskId);
    }
}

} // namespace Services
