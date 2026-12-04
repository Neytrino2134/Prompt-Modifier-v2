#include "TripoClient.h"
#include "TripoModels.h"
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QUrl>
#include <QUuid>
#include <QPointer>
#include <QMimeDatabase>
#include <algorithm>

namespace Services {

static const char* KEY_TRIPO_ENABLED = "settings_tripo_enabled";
static const char* KEY_TRIPO_API_KEY = "tripo_api_key";
static const char* KEY_TRIPO_MODEL_VERSION = "settings_tripo_model_version";

TripoClient& TripoClient::instance() {
    static TripoClient client;
    return client;
}

TripoClient::TripoClient(QObject* parent)
    : QObject(parent), m_net(std::make_unique<QNetworkAccessManager>(this)) {
    QSettings s("PromptModifier2","PromptModifierApp");
    m_apiKey = s.value(KEY_TRIPO_API_KEY, s.value("settings_tripo_api_key", "")).toString().trimmed();
    if (m_apiKey.isEmpty()) {
        m_apiKey = qEnvironmentVariable("TRIPO_API_KEY").trimmed();
    }
    m_enabled = s.value(KEY_TRIPO_ENABLED, true).toBool();
    m_modelVersion = Tripo::normalizeModel(s.value(KEY_TRIPO_MODEL_VERSION, Tripo::kDefaultModel).toString());
}

void TripoClient::setApiKey(const QString& apiKey) {
    m_apiKey = apiKey.trimmed();
    QSettings s("PromptModifier2","PromptModifierApp");
    if(m_persistSettings)s.setValue(KEY_TRIPO_API_KEY, m_apiKey);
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
    m_modelVersion = Tripo::normalizeModel(version);
    QSettings s("PromptModifier2","PromptModifierApp");
    if(m_persistSettings)s.setValue(KEY_TRIPO_MODEL_VERSION, m_modelVersion);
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
    QSettings s("PromptModifier2","PromptModifierApp");
    if(m_persistSettings)s.setValue(KEY_TRIPO_ENABLED, m_enabled);
    emit configChanged();
}

namespace {
// Fields shared by image-to-model and multiview-to-model (API v3).
void addGenerationOptions(QJsonObject& root, const TripoGenerateRequest& req) {
    const QString model = Tripo::normalizeModel(req.modelVersion);
    root["model"] = model;
    root["texture"] = req.texture;
    root["pbr"] = req.texture && req.pbr;
    if (req.texture) {
        root["texture_quality"] = req.textureQuality.isEmpty() ? "standard" : req.textureQuality;
        root["texture_alignment"] = req.textureAlignment.isEmpty() ? "original_image" : req.textureAlignment;
        if (req.textureSeed >= 0) root["texture_seed"] = req.textureSeed;
    }
    const auto* option = Tripo::findModel(model);
    const bool quad = req.quadMesh && option && option->maxQuadFaces > 0;
    if (quad) root["quad"] = true;
    if (req.faceLimit > 0 && option)
        root["face_limit"] = std::min(req.faceLimit, quad ? option->maxQuadFaces : option->maxFaces);
    if (req.modelSeed >= 0) root["model_seed"] = req.modelSeed;
}

// Readable text for a failed request: the HTTP status, then Tripo's own message and hint.
QString describeFailure(QNetworkReply* reply, const QByteArray& body) {
    const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QJsonObject root = QJsonDocument::fromJson(body).object();
    const int code = root.value("code").toInt(-1);
    QString message = root.value("message").toString();
    const QString suggestion = root.value("suggestion").toString();
    if (http == 401 || code == 2 || code == 1002)
        return "Tripo rejected the API key (HTTP 401). Check the Tripo key in Settings > API keys.";
    if (code == 2010)
        return "Not enough Tripo credits (HTTP 403). Top up the Tripo balance and try again.";
    if (code == 2015)
        return "This Tripo model version has been retired. Pick another model in the node.";
    if (message.isEmpty()) message = reply->errorString();
    if (!suggestion.isEmpty()) message += " " + suggestion;
    return http > 0 ? QString("Tripo error (HTTP %1): %2").arg(http).arg(message) : message;
}
} // namespace

QJsonObject TripoClient::buildImageToModelPayload(const QString& fileToken, const TripoGenerateRequest& req) {
    QJsonObject root;
    root["type"] = "image_to_model"; // picks the endpoint; not sent
    root["input"] = fileToken;
    addGenerationOptions(root, req);
    return root;
}

QJsonObject TripoClient::buildMultiviewPayload(const QStringList& fileTokens, const TripoGenerateRequest& req) {
    static const char* views[] = {"front", "left", "back", "right"};
    QJsonObject root;
    root["type"] = "multiview_to_model";
    QJsonArray inputs;
    for (int i = 0; i < fileTokens.size() && i < 4; ++i)
        if (!fileTokens[i].isEmpty()) inputs.append(QJsonObject{{views[i], fileTokens[i]}});
    root["inputs"] = inputs;
    addGenerationOptions(root, req);
    return root;
}

TripoTaskResult TripoClient::parseTaskResponse(const QJsonObject& json, QString* error) {
    TripoTaskResult res;
    if(error)error->clear();
    if(!json.value("code").isDouble() || (json.value("code").toInt()==0 && !json.value("data").isObject())){res.status="failed";res.errorMessage="Malformed Tripo response";if(error)*error=res.errorMessage;return res;}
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
    const auto first = [&](std::initializer_list<const char*> keys) {
        for (const char* key : keys)
            if (const auto value = outputObj.value(key).toString(); !value.isEmpty()) return value;
        return QString();
    };
    res.output.modelUrl = first({"model_url", "pbr_model", "model"});
    res.output.baseModelUrl = first({"base_model_url", "base_model"});
    res.output.renderedImageUrl = first({"rendered_image_url", "rendered_image"});
    res.output.thumbnailUrl = first({"thumbnail_url", "thumbnail"});
    if (data.value("files_expired").toBool())
        res.errorMessage = "Tripo has deleted the files of this task (outputs are kept for 7 days).";

    res.errorMessage = data.value("error_message").toString(res.errorMessage);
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

QNetworkReply* TripoClient::uploadImage(
    const QString& filePath,
    std::function<void(bool success, const QString& fileToken, const QString& error)> callback
) {
    if (filePath.isEmpty() || !QFile::exists(filePath)) {
        if (callback) callback(false, "", "Input image file does not exist: " + filePath);
        return nullptr;
    }

    auto* multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart imagePart;
    QFileInfo fi(filePath);
    imagePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                        QVariant(QString("form-data; name=\"file\"; filename=\"%1\"").arg(fi.fileName())));
    imagePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant(QMimeDatabase().mimeTypeForFile(filePath).name()));

    auto* file = new QFile(filePath, multiPart);
    if (!file->open(QIODevice::ReadOnly)) {
        delete multiPart;
        if (callback) callback(false, "", "Cannot open file for reading: " + filePath);
        return nullptr;
    }
    imagePart.setBodyDevice(file);
    multiPart->append(imagePart);

    QNetworkRequest request(QUrl(m_apiBase + "/files"));
    request.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());

    request.setTransferTimeout(m_timeoutMs);
    QNetworkReply* reply = m_net->post(request, multiPart);
    multiPart->setParent(reply);

    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        reply->deleteLater();
        const QByteArray responseData = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            if (callback) callback(false, "", describeFailure(reply, responseData));
            return;
        }

        QJsonParseError parseErr;
        const QJsonDocument doc = QJsonDocument::fromJson(responseData, &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
            if (callback) callback(false, "", "Failed to parse upload JSON response");
            return;
        }

        const QJsonObject root = doc.object();
        const int code = root.value("code").toInt(-1);
        if (code != 0) {
            if (callback) callback(false, "", describeFailure(reply, responseData));
            return;
        }

        const QJsonObject data = root.value("data").toObject();
        QString token = data.value("file_token").toString();
        if (token.isEmpty()) token = data.value("image_token").toString();

        if (token.isEmpty()) {
            if (callback) callback(false, "", "Upload succeeded but no file_token was returned");
            return;
        }

        if (callback) callback(true, token, "");
    });
    return reply;
}

QNetworkReply* TripoClient::submitTask(
    const QJsonObject& payload,
    std::function<void(bool success, const QString& taskId, const QString& error)> callback
) {
    QJsonObject body = payload;
    const QString type = body.take("type").toString();
    const QString endpoint = type == "multiview_to_model" ? "/generation/multiview-to-model" : "/generation/image-to-model";
    QNetworkRequest request(QUrl(m_apiBase + endpoint));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());

    request.setTransferTimeout(m_timeoutMs);
    QNetworkReply* reply = m_net->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));

    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        reply->deleteLater();
        const QByteArray responseData = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            if (callback) callback(false, "", describeFailure(reply, responseData));
            return;
        }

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
    return reply;
}

QNetworkReply* TripoClient::getTaskStatus(
    const QString& taskId,
    std::function<void(bool success, const TripoTaskResult& result)> callback
) {
    QNetworkRequest request(QUrl(m_apiBase + "/tasks/" + taskId));
    request.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());

    request.setTransferTimeout(m_timeoutMs);
    QNetworkReply* reply = m_net->get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        reply->deleteLater();
        const QByteArray responseData = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            TripoTaskResult errResult;
            errResult.status = "failed";
            errResult.errorMessage = describeFailure(reply, responseData);
            if (callback) callback(false, errResult);
            return;
        }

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
    return reply;
}

QNetworkReply* TripoClient::downloadFile(const QString& url, const QString& path, std::function<void(bool, const QString&, const QString&)> callback) {
    if (url.isEmpty() || path.isEmpty()) {
        if (callback) callback(false, path, "Nothing to download");
        return nullptr;
    }
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(std::max(m_timeoutMs, 120000));
    QNetworkReply* reply = m_net->get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, path, callback]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            if (callback) callback(false, path, reply->errorString());
            return;
        }
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(reply->readAll()) < 0) {
            if (callback) callback(false, path, "Cannot write " + path);
            return;
        }
        file.close();
        if (callback) callback(true, path, "");
    });
    return reply;
}

QNetworkReply* TripoClient::fetchBalance(std::function<void(bool success, double balance, const QString& error)> callback) {
    if (!hasApiKey()) {
        if (callback) callback(false, 0, "Tripo API key is missing. Add it in Settings > API keys.");
        return nullptr;
    }
    QNetworkRequest request(QUrl(m_apiBase + "/account/balance"));
    request.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());
    request.setTransferTimeout(m_timeoutMs);
    QNetworkReply* reply = m_net->get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        const QJsonObject root = QJsonDocument::fromJson(body).object();
        if (reply->error() != QNetworkReply::NoError || root.value("code").toInt(-1) != 0) {
            if (callback) callback(false, 0, describeFailure(reply, body));
            return;
        }
        if (callback) callback(true, root.value("data").toObject().value("balance").toDouble(), "");
    });
    return reply;
}

TripoClient::TripoClient(QString base,QString key,int interval,int timeout,QObject* parent)
    : QObject(parent),m_persistSettings(false),m_pollIntervalMs(std::max(1,interval)),m_timeoutMs(std::max(1,timeout)),m_apiKey(std::move(key)),m_apiBase(std::move(base)),m_net(std::make_unique<QNetworkAccessManager>(this)) {}
TripoClient::~TripoClient(){const auto jobs=m_generations;m_generations.clear();for(const auto& job:jobs)if(job->reply)job->reply->abort();}
QString TripoClient::startGeneration(const TripoGenerateRequest& request,std::function<void(int,const QString&)> progress,std::function<void(bool,const TripoTaskResult&)> done) {
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);auto job=std::make_shared<Generation>();job->request=request;job->progress=std::move(progress);job->done=std::move(done);
    job->paths={request.frontImagePath};if(request.mode=="multiview_to_3d")job->paths<<request.leftImagePath<<request.backImagePath<<request.rightImagePath;
    job->tokens=QStringList(job->paths.size(),QString{});m_generations.insert(id,job);
    QTimer::singleShot(0,this,[this,id]{auto job=m_generations.value(id);if(!job)return;
        QString error;if(!m_enabled)error="Tripo integration is disabled.";else if(!hasApiKey())error="Tripo API key is missing. Add it in Settings > API keys.";
        else if(job->request.mode!="image_to_3d" && job->request.mode!="multiview_to_3d")error="Unsupported Tripo generation mode.";
        else if(job->paths.first().isEmpty())error="Front image is required.";
        for(const auto& path:job->paths)if(!path.isEmpty() && !QFileInfo(path).isFile())error="Input image does not exist: "+path;
        if(!error.isEmpty()){TripoTaskResult result;result.status="failed";result.errorMessage=error;finish(id,false,result);return;}advance(id);
    });return id;
}
QString TripoClient::resumeGeneration(const QString& remoteId,std::function<void(int,const QString&)> progress,std::function<void(bool,const TripoTaskResult&)> done) {
    if(remoteId.isEmpty())return {};
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto job=std::make_shared<Generation>();job->remoteId=remoteId;job->progress=std::move(progress);job->done=std::move(done);
    m_generations.insert(id,job);poll(id);return id;
}
void TripoClient::finish(const QString& id,bool success,TripoTaskResult result) {
    auto job=m_generations.take(id);if(!job)return;if(result.taskId.isEmpty())result.taskId=job->remoteId;
    if(job->done)job->done(success,result);
}
void TripoClient::advance(const QString& id) {
    auto job=m_generations.value(id);if(!job)return;
    while(job->view<job->paths.size() && job->paths[job->view].isEmpty())++job->view;
    if(job->view<job->paths.size()) {
        const int view=job->view;if(job->progress)job->progress(5+view*5,"Uploading view "+QString::number(view+1));
        if(!m_generations.contains(id))return;
        job->reply=uploadImage(job->paths[view],[this,id,view](bool ok,const QString& token,const QString& error){auto current=m_generations.value(id);if(!current)return;
            current->reply.clear();if(!ok){TripoTaskResult result;result.status="failed";result.errorMessage=error;finish(id,false,result);return;}
            current->tokens[view]=token;++current->view;advance(id);
        });return;
    }
    int views=0;for(const auto& token:job->tokens)views+=!token.isEmpty();
    // Tripo needs at least two views for multiview-to-model; a lone front view goes through image-to-model.
    const auto payload=job->request.mode=="image_to_3d"||views<2?buildImageToModelPayload(job->tokens.first(),job->request):buildMultiviewPayload(job->tokens,job->request);
    job->submitting=true;job->reply=submitTask(payload,[this,id](bool ok,const QString& remote,const QString& error){auto current=m_generations.value(id);if(!current)return;
        current->reply.clear();current->submitting=false;if(!ok){TripoTaskResult result;result.status="interrupted";result.errorMessage="Submission failed; do not resend automatically. "+error;finish(id,false,result);return;}
        current->remoteId=remote;emit taskSubmitted(id,remote);if(m_generations.contains(id))poll(id);
    });
}
void TripoClient::poll(const QString& id) {
    auto job=m_generations.value(id);if(!job)return;
    if(++job->polls>300){TripoTaskResult result;result.status="interrupted";result.errorMessage="Stopped monitoring after polling limit; remote task may still be running.";finish(id,false,result);return;}
    QTimer::singleShot(m_pollIntervalMs,this,[this,id]{auto job=m_generations.value(id);if(!job)return;
        job->reply=getTaskStatus(job->remoteId,[this,id](bool ok,const TripoTaskResult& result){auto current=m_generations.value(id);if(!current)return;current->reply.clear();
            if(!ok){auto interrupted=result;interrupted.status="interrupted";finish(id,false,interrupted);return;}
            if(result.status=="success") {if(result.output.modelUrl.isEmpty()){auto bad=result;bad.status="failed";bad.errorMessage="Completed task returned no model URL.";finish(id,false,bad);}else finish(id,true,result);return;}
            if(result.status=="failed" || result.status=="cancelled" || result.status=="banned" || result.status=="expired"){finish(id,false,result);return;}
            if(result.status!="queued" && result.status!="running"){auto bad=result;bad.status="failed";bad.errorMessage="Unknown task status: "+result.status;finish(id,false,bad);return;}
            if(current->progress)current->progress(std::clamp(result.progress,0,99),result.status);poll(id);
        });
    });
}
void TripoClient::cancelTask(const QString& id) {
    QString local=id;if(!m_generations.contains(local))for(auto it=m_generations.cbegin();it!=m_generations.cend();++it)if(it.value()->remoteId==id){local=it.key();break;}
    auto job=m_generations.value(local);if(!job)return;TripoTaskResult result;result.taskId=job->remoteId;
    result.status=job->submitting?"interrupted":"cancelled";
    result.errorMessage=job->remoteId.isEmpty()?"Local workflow stopped; a submitted remote task may continue.":"Stopped local monitoring; remote task "+job->remoteId+" may continue.";
    auto reply=job->reply;finish(local,false,result);if(reply)reply->abort();
}
} // namespace Services
