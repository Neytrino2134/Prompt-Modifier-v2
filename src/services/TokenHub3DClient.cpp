#include "TokenHub3DClient.h"
#include "TokenHub3DModels.h"
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QBuffer>
#include <QJsonDocument>
#include <QJsonArray>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <algorithm>

namespace Services {

namespace {
const char *KEY_API_KEY = "tokenhub_api_key";
const char *KEY_REGION = "tokenhub_region";
constexpr int kPollIntervalMs = 5000;
constexpr qint64 kTimeoutMs = 15 * 60 * 1000;
constexpr int kMaxSubmitRetries = 5;
constexpr int kMaxQueryErrors = 8;
constexpr qint64 kMaxBase64Bytes = 6000000; // "6 MB after encoding"; decimal MB to stay on the safe side
constexpr int kMinSide = 128;
constexpr int kMaxSide = 5000;

QString codeText(const QJsonValue &value) {
    // TokenHub sends the business code as a string ("401002"), on 429 sometimes as a number.
    if (value.isDouble()) return QString::number(qint64(value.toDouble()));
    return value.toString();
}

QJsonObject errorObject(const QJsonObject &root) {
    if (root.value("error").isObject()) return root.value("error").toObject();
    return {};
}

int retryAfterMs(QNetworkReply *reply, int attempt) {
    bool ok = false;
    const int seconds = QString::fromLatin1(reply->rawHeader("Retry-After")).trimmed().toInt(&ok);
    if (ok && seconds > 0) return std::min(seconds, 120) * 1000;
    return std::min(5000 << std::min(attempt, 4), 60000);
}

bool neverReachedServer(QNetworkReply::NetworkError error) {
    return error == QNetworkReply::HostNotFoundError || error == QNetworkReply::ConnectionRefusedError;
}
} // namespace

TokenHub3DClient &TokenHub3DClient::instance() {
    static TokenHub3DClient client;
    return client;
}

TokenHub3DClient::TokenHub3DClient(QObject *parent)
    : QObject(parent), m_net(std::make_unique<QNetworkAccessManager>(this)) {
    QSettings s("PromptModifier2", "PromptModifierApp");
    m_apiKey = s.value(KEY_API_KEY, "").toString().trimmed();
    if (m_apiKey.isEmpty()) m_apiKey = qEnvironmentVariable("TOKENHUB_API_KEY").trimmed();
    m_region = QString::fromLatin1(TokenHub3D::findRegion(s.value(KEY_REGION, TokenHub3D::kDefaultRegion).toString()).id);
}

TokenHub3DClient::~TokenHub3DClient() {
    const auto jobs = m_generations;
    m_generations.clear();
    for (const auto &job : jobs)
        if (job->reply) job->reply->abort();
}

void TokenHub3DClient::setApiKey(const QString &apiKey) {
    m_apiKey = apiKey.trimmed();
    QSettings("PromptModifier2", "PromptModifierApp").setValue(KEY_API_KEY, m_apiKey);
    emit configChanged();
}

void TokenHub3DClient::setRegion(const QString &regionId) {
    m_region = QString::fromLatin1(TokenHub3D::findRegion(regionId).id);
    QSettings("PromptModifier2", "PromptModifierApp").setValue(KEY_REGION, m_region);
    emit configChanged();
}

QString TokenHub3DClient::apiBase(bool backup) const {
    const auto &region = TokenHub3D::findRegion(m_region);
    return QString::fromLatin1(backup ? region.backupHost : region.primaryHost);
}

QJsonObject TokenHub3DClient::buildSubmitPayload(const TokenHub3DRequest &req, const QByteArray &imageBase64) {
    const auto model = TokenHub3D::normalizeModel(req.model);
    const auto *option = TokenHub3D::findModel(model);
    QJsonObject root;
    root["model"] = model;
    if (!imageBase64.isEmpty())
        root["image_base64"] = QString::fromLatin1(imageBase64);
    else
        root["prompt"] = req.prompt.trimmed();
    const bool geometry = req.generateType == "Geometry";
    root["generate_type"] = geometry ? "Geometry" : "Normal";
    if (req.faceCount > 0 && option) {
        root["face_count"] = std::clamp(req.faceCount, option->minFaces, option->maxFaces);
        if (req.faceStrict) root["face_strict_mode"] = true;
    }
    if (imageBase64.isEmpty() && !req.style.isEmpty()) root["style"] = req.style;
    if (!geometry) {
        if (req.enablePbr) root["enable_pbr"] = true;
        if (req.seamless) root["seam_less"] = true;
        if (!req.textureResolution.isEmpty()) root["tex_res"] = req.textureResolution;
        if (req.bakeLighting) root["bake_lighting"] = true;
    }
    // result_format is left out on purpose: without it Normal returns obj (zip) + glb, Geometry returns glb.
    return root;
}

TokenHub3DResult TokenHub3DClient::parseJob(const QJsonObject &json) {
    TokenHub3DResult res;
    res.taskId = json.value("id").toString();
    res.requestId = json.value("request_id").toString();
    res.status = json.value("status").toString().toLower();
    for (const auto &value : json.value("data").toArray()) {
        const auto item = value.toObject();
        if (item.value("type").toString().compare("glb", Qt::CaseInsensitive) != 0) continue;
        res.modelUrl = item.value("url").toString();
        res.previewUrl = item.value("preview_image_url").toString();
    }
    if (res.previewUrl.isEmpty())
        for (const auto &value : json.value("data").toArray())
            if (const auto url = value.toObject().value("preview_image_url").toString(); !url.isEmpty()) {
                res.previewUrl = url;
                break;
            }
    // Failed tasks have no documented error fields; read the usual places.
    const auto error = json.value("error");
    if (error.isObject()) {
        const auto object = error.toObject();
        res.errorMessage = object.value("message").toString();
        if (const auto code = codeText(object.value("code")); !code.isEmpty())
            res.errorMessage = QString("%1 (code %2)").arg(res.errorMessage, code);
    } else if (error.isString()) {
        res.errorMessage = error.toString();
    }
    for (const char *key : {"error_message", "message", "status_msg"})
        if (res.errorMessage.isEmpty()) res.errorMessage = json.value(key).toString();
    return res;
}

QString TokenHub3DClient::describeFailure(int http, const QByteArray &body, const QString &networkError) {
    const auto root = QJsonDocument::fromJson(body).object();
    const auto error = errorObject(root);
    const QString code = codeText(error.value("code"));
    QString message = error.value("message").toString();
    if (message.isEmpty()) message = root.value("message").toString();
    QString requestId = error.value("request_id").toString();
    if (requestId.isEmpty()) requestId = root.value("request_id").toString();
    const QString tail = requestId.isEmpty() ? QString() : " Request ID: " + requestId + ".";

    QString text;
    if (http == 401)
        text = "TokenHub rejected the API key (HTTP 401" + (code.isEmpty() ? QString() : ", code " + code) +
               "). Check the TokenHub key and region in Settings > API keys.";
    else if (http == 402 || code == "403004" || code == "401007" || code == "401008")
        text = "TokenHub billing: " + (message.isEmpty() ? QString("no free quota and postpaid is not enabled, or the account is overdue.") : message) +
               " Enable postpaid or top up in the TokenHub console.";
    else if (http == 403)
        text = "TokenHub denied access (HTTP 403" + (code.isEmpty() ? QString() : ", code " + code) + "): " +
               (message.isEmpty() ? QString("no permission for this model.") : message) + " Check the TokenHub key and region.";
    else if (http == 429)
        text = "TokenHub limit reached (HTTP 429" + (code.isEmpty() ? QString() : ", code " + code) + "): " +
               (message.isEmpty() ? QString("too many requests or concurrent tasks.") : message);
    else if (http == 451)
        text = "TokenHub content filter blocked the request: " + (message.isEmpty() ? QString("input or output triggered a security policy.") : message);
    else if (http > 0)
        text = QString("TokenHub error (HTTP %1%2): %3").arg(http).arg(code.isEmpty() ? QString() : ", code " + code,
                                                                   message.isEmpty() ? networkError : message);
    else
        text = "Cannot reach TokenHub: " + networkError;
    return text + tail;
}

bool TokenHub3DClient::encodeImage(const QString &path, QByteArray *base64, QString *error) {
    const auto fail = [&](const QString &text) {
        if (error) *error = text;
        return false;
    };
    QImageReader reader(path);
    const QByteArray format = reader.format().toLower();
    const QSize size = reader.size();
    if (!reader.canRead() || !size.isValid()) return fail("Cannot read the input image: " + path);
    if (std::min(size.width(), size.height()) < kMinSide)
        return fail(QString("Hy3D needs an image with both sides of at least %1 px (this one is %2x%3).")
                        .arg(kMinSide).arg(size.width()).arg(size.height()));
    const bool supported = format == "png" || format == "jpeg" || format == "jpg" || format == "webp";
    const bool fitsSides = std::max(size.width(), size.height()) <= kMaxSide;
    if (supported && fitsSides && (QFileInfo(path).size() + 2) / 3 * 4 <= kMaxBase64Bytes) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return fail("Cannot open the input image: " + path);
        *base64 = file.readAll().toBase64();
        return true;
    }
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull()) return fail("Cannot decode the input image: " + path);
    // JPEG has no alpha: flatten onto white, then shrink until the base64 fits.
    double scale = std::min(1.0, double(kMaxSide) / std::max(image.width(), image.height()));
    for (int attempt = 0; attempt < 8; ++attempt) {
        const QSize target(std::max(1, int(image.width() * scale)), std::max(1, int(image.height() * scale)));
        if (std::min(target.width(), target.height()) < kMinSide)
            return fail("The input image cannot be shrunk under the 6 MB limit without going below 128 px.");
        QImage flat(target, QImage::Format_RGB32);
        flat.fill(Qt::white);
        QPainter painter(&flat);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(QRect(QPoint(0, 0), target), image);
        painter.end();
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        flat.save(&buffer, "JPEG", attempt < 2 ? 92 : 85);
        if ((bytes.size() + 2) / 3 * 4 <= kMaxBase64Bytes) {
            *base64 = bytes.toBase64();
            return true;
        }
        if (attempt >= 1) scale *= 0.8;
    }
    return fail("The input image is too large for Hy3D (6 MB limit).");
}

QNetworkReply *TokenHub3DClient::post(const QString &base, const QString &path, const QJsonObject &body, const QString &key) {
    QNetworkRequest request(QUrl(base + path));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", ("Bearer " + key).toUtf8());
    request.setTransferTimeout(120000);
    return m_net->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
}

QString TokenHub3DClient::startGeneration(const TokenHub3DRequest &request,
                                          std::function<void(int, const QString &)> progress,
                                          std::function<void(bool, const TokenHub3DResult &)> done) {
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto job = std::make_shared<Generation>();
    job->request = request;
    job->request.model = TokenHub3D::normalizeModel(request.model);
    job->progress = std::move(progress);
    job->done = std::move(done);
    job->clock.start();
    m_generations.insert(id, job);
    QTimer::singleShot(0, this, [this, id] {
        auto job = m_generations.value(id);
        if (!job) return;
        const auto &req = job->request;
        QString error;
        const bool image = !req.imagePath.isEmpty();
        if (!hasApiKey()) error = "TokenHub API key is missing. Add it in Settings > API keys.";
        else if (image && !req.prompt.trimmed().isEmpty()) error = "Hy3D takes either an image or a text prompt, not both. Clear one of them.";
        else if (!image && req.prompt.trimmed().isEmpty()) error = "Add a source image or a text prompt first.";
        else if (!image && req.prompt.trimmed().size() > 1024) error = "The Hy3D prompt is limited to 1024 characters.";
        else if (image && !req.style.isEmpty()) error = "Hy3D styles work with text input only.";
        else if (image && !QFileInfo(req.imagePath).isFile()) error = "Input image does not exist: " + req.imagePath;
        if (!error.isEmpty()) {
            TokenHub3DResult result;
            result.status = "failed";
            result.errorMessage = error;
            finish(id, false, result);
            return;
        }
        if (job->progress) job->progress(2, image ? "preparing" : "submitting");
        if (!image) {
            submit(id, {});
            return;
        }
        // Decoding and re-encoding a large image can take a second: keep it off the UI thread.
        QPointer<TokenHub3DClient> self(this);
        const QString path = req.imagePath;
        QThreadPool::globalInstance()->start([self, id, path] {
            QByteArray base64;
            QString error;
            const bool ok = encodeImage(path, &base64, &error);
            if (!self) return;
            QMetaObject::invokeMethod(self, [self, id, ok, base64, error] {
                if (!self || !self->m_generations.contains(id)) return;
                if (!ok) {
                    TokenHub3DResult result;
                    result.status = "failed";
                    result.errorMessage = error;
                    self->finish(id, false, result);
                    return;
                }
                self->submit(id, base64);
            }, Qt::QueuedConnection);
        });
    });
    return id;
}

void TokenHub3DClient::submit(const QString &id, const QByteArray &imageBase64) {
    auto job = m_generations.value(id);
    if (!job) return;
    if (job->progress) job->progress(4, "submitting");
    if (!m_generations.contains(id)) return;
    job->submitting = true;
    job->reply = post(apiBase(job->backupHost), "/v1/api/3d/submit", buildSubmitPayload(job->request, imageBase64), m_apiKey);
    QNetworkReply *reply = job->reply;
    connect(reply, &QNetworkReply::finished, this, [this, id, reply, imageBase64] {
        reply->deleteLater();
        auto job = m_generations.value(id);
        if (!job) return;
        job->reply.clear();
        job->submitting = false;
        const QByteArray body = reply->readAll();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || http >= 400) {
            if (http == 0 && neverReachedServer(reply->error()) && !job->backupHost) {
                job->backupHost = true; // the request never left: safe to send once through the .tech host
                submit(id, imageBase64);
                return;
            }
            if (http == 429 && ++job->submitAttempts <= kMaxSubmitRetries) {
                // A rejected submit is not billed; wait for a free concurrency slot.
                if (job->progress) job->progress(3, "waiting for a free TokenHub slot");
                QTimer::singleShot(retryAfterMs(reply, job->submitAttempts), this, [this, id, imageBase64] { submit(id, imageBase64); });
                return;
            }
            TokenHub3DResult result;
            const bool unknown = http == 0 && !neverReachedServer(reply->error());
            result.status = unknown ? "interrupted" : "failed";
            result.errorMessage = (unknown ? "Submission outcome unknown; not resent automatically. " : QString()) +
                                  describeFailure(http, body, reply->errorString());
            finish(id, false, result);
            return;
        }
        const auto parsed = parseJob(QJsonDocument::fromJson(body).object());
        if (parsed.taskId.isEmpty()) {
            TokenHub3DResult result;
            result.status = "interrupted";
            result.requestId = parsed.requestId;
            result.errorMessage = "TokenHub accepted the request but returned no task id." +
                                  (parsed.requestId.isEmpty() ? QString() : " Request ID: " + parsed.requestId + ".");
            finish(id, false, result);
            return;
        }
        job->remoteId = parsed.taskId;
        job->clock.restart();
        emit taskSubmitted(id, parsed.taskId);
        if (!m_generations.contains(id)) return;
        if (job->progress) job->progress(5, parsed.status.isEmpty() ? "queued" : parsed.status);
        if (m_generations.contains(id)) poll(id, kPollIntervalMs);
    });
}

QString TokenHub3DClient::resumeGeneration(const QString &remoteId, const QString &model,
                                           std::function<void(int, const QString &)> progress,
                                           std::function<void(bool, const TokenHub3DResult &)> done) {
    if (remoteId.isEmpty()) return {};
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto job = std::make_shared<Generation>();
    job->request.model = TokenHub3D::normalizeModel(model);
    job->remoteId = remoteId;
    job->progress = std::move(progress);
    job->done = std::move(done);
    job->clock.start();
    m_generations.insert(id, job);
    if (!hasApiKey()) {
        QTimer::singleShot(0, this, [this, id] {
            TokenHub3DResult result;
            result.status = "interrupted";
            result.errorMessage = "TokenHub API key is missing. Add it in Settings > API keys.";
            finish(id, false, result);
        });
        return id;
    }
    poll(id, 0);
    return id;
}

void TokenHub3DClient::poll(const QString &id, int delayMs) {
    QTimer::singleShot(delayMs, this, [this, id] {
        auto job = m_generations.value(id);
        if (!job) return;
        if (job->clock.elapsed() > kTimeoutMs) {
            TokenHub3DResult result;
            result.status = "interrupted";
            result.errorMessage = "Stopped waiting after 15 minutes. The Hy3D task " + job->remoteId +
                                  " may still finish: load it again by its task ID.";
            finish(id, false, result);
            return;
        }
        job->reply = post(apiBase(job->backupHost), "/v1/api/3d/query",
                          QJsonObject{{"model", job->request.model}, {"id", job->remoteId}}, m_apiKey);
        QNetworkReply *reply = job->reply;
        connect(reply, &QNetworkReply::finished, this, [this, id, reply] {
            reply->deleteLater();
            auto job = m_generations.value(id);
            if (!job) return;
            job->reply.clear();
            const QByteArray body = reply->readAll();
            const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() != QNetworkReply::NoError || http >= 400) {
                const bool transient = http == 0 || http == 429 || http >= 500;
                if (transient && ++job->queryErrors <= kMaxQueryErrors) {
                    if (http == 0 && !job->backupHost) job->backupHost = true; // query is free: try the .tech host
                    poll(id, http == 429 ? retryAfterMs(reply, job->queryErrors) : std::min(kPollIntervalMs << std::min(job->queryErrors, 3), 40000));
                    return;
                }
                TokenHub3DResult result;
                result.status = "interrupted";
                result.errorMessage = describeFailure(http, body, reply->errorString());
                finish(id, false, result);
                return;
            }
            job->queryErrors = 0;
            auto result = parseJob(QJsonDocument::fromJson(body).object());
            result.taskId = job->remoteId;
            if (result.status == "completed") {
                if (result.modelUrl.isEmpty()) {
                    result.status = "failed";
                    result.errorMessage = "The Hy3D task finished but returned no GLB file.";
                    finish(id, false, result);
                } else {
                    finish(id, true, result);
                }
                return;
            }
            if (result.status == "failed") {
                if (result.errorMessage.isEmpty()) result.errorMessage = "Hy3D generation failed.";
                if (!result.requestId.isEmpty()) result.errorMessage += " Request ID: " + result.requestId + ".";
                finish(id, false, result);
                return;
            }
            if (result.status != "queued" && result.status != "in_progress") {
                result.errorMessage = "Unknown Hy3D task status: " + (result.status.isEmpty() ? QString("(empty)") : result.status);
                result.status = "failed";
                finish(id, false, result);
                return;
            }
            // TokenHub reports no percentage: estimate from elapsed time, never reaching 100.
            const int estimate = result.status == "queued" ? 5 : 10 + int(std::min<qint64>(85, job->clock.elapsed() / 3000));
            if (job->progress) job->progress(estimate, result.status);
            if (m_generations.contains(id)) poll(id, kPollIntervalMs);
        });
    });
}

void TokenHub3DClient::finish(const QString &id, bool success, TokenHub3DResult result) {
    auto job = m_generations.take(id);
    if (!job) return;
    if (result.taskId.isEmpty()) result.taskId = job->remoteId;
    if (job->done) job->done(success, result);
}

void TokenHub3DClient::cancelTask(const QString &id) {
    QString local = id;
    if (!m_generations.contains(local))
        for (auto it = m_generations.cbegin(); it != m_generations.cend(); ++it)
            if (it.value()->remoteId == id) {
                local = it.key();
                break;
            }
    auto job = m_generations.value(local);
    if (!job) return;
    TokenHub3DResult result;
    result.taskId = job->remoteId;
    result.status = job->submitting ? "interrupted" : "cancelled";
    result.errorMessage = job->remoteId.isEmpty()
                              ? "Local workflow stopped; a submitted Hy3D task may continue and is still billed."
                              : "Stopped watching Hy3D task " + job->remoteId + ". TokenHub has no cancel: the task continues and is billed.";
    auto reply = job->reply;
    finish(local, false, result);
    if (reply) reply->abort();
}

void TokenHub3DClient::verifyKey(const QString &apiKey, const QString &regionId,
                                 std::function<void(bool, const QString &)> done) {
    const QString key = apiKey.trimmed();
    if (key.isEmpty()) {
        if (done) done(false, "Enter the TokenHub API key first.");
        return;
    }
    const auto &region = TokenHub3D::findRegion(regionId);
    // A made-up id: the server checks the key first, then fails to find the task. No credits are spent.
    QNetworkReply *reply = post(QString::fromLatin1(region.primaryHost), "/v1/api/3d/query",
                                QJsonObject{{"model", TokenHub3D::kDefaultModel}, {"id", "pm2-key-check-0"}}, key);
    connect(reply, &QNetworkReply::finished, this, [reply, done, label = QString::fromLatin1(region.label)] {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (!done) return;
        if (http == 0) {
            done(false, describeFailure(0, body, reply->errorString()));
            return;
        }
        if (http == 401 || http == 403 || http >= 500) {
            done(false, describeFailure(http, body, reply->errorString()) + " Region: " + label + ".");
            return;
        }
        if (http == 402) {
            done(true, "The key works (" + label + "), but billing is not ready: " + describeFailure(http, body, reply->errorString()));
            return;
        }
        done(true, "The TokenHub key works (" + label + ").");
    });
}

} // namespace Services
