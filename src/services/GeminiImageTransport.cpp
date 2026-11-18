#include "GeminiClient.h"
#include "ImageExecutionService.h"
#include "LogService.h"
#include "ImageProcessing.h"
#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QImage>
#include <QBuffer>
#include <QUrlQuery>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <QThreadPool>
#include <atomic>
#include <memory>

namespace Services {

void GeminiClient::generateImage(const QString &prompt, const QString &model, const QString &aspectRatio,
                                 const QString &resolution, GenerationQueue::Done callback) {
    ImageRequest r;
    r.prompt = prompt;
    r.model = model;
    r.aspectRatio = aspectRatio;
    r.resolution = resolution;
    submitImage(r, std::move(callback));
}

void GeminiClient::editImage(const QString &source, const QString &reference, const QString &prompt,
                             const QString &ratio, const QString &resolution, bool outpaint,
                             GenerationQueue::Done callback) {
    ImageRequest r;
    r.prompt = prompt;
    r.images << source;
    if (!reference.isEmpty())
        r.images << reference;
    r.aspectRatio = ratio;
    r.resolution = resolution;
    r.outpaint = outpaint;
    submitImage(r, std::move(callback));
}

QString GeminiClient::submitImage(const ImageRequest &request, GenerationQueue::Done callback) {
    return ImageExecutionService::instance().submit(request, std::move(callback));
}

GenerationQueue::Cancel GeminiClient::dispatchImage(const ImageRequest &r, GenerationQueue::Done callback) {
    if (!hasApiKey()) {
        callback(false, {}, "Gemini API key is required.");
        return {};
    }
    if (!QRegularExpression("^[a-zA-Z0-9._-]+$").match(r.model).hasMatch()) {
        callback(false, {}, "Invalid model identifier.");
        return {};
    }
    // Reference decoding / PNG + base64 encoding and the result decode / save run on worker threads;
    // the GUI thread only starts the request and delivers the callback.
    struct State {
        std::atomic<bool> cancelled{false};
        QPointer<QNetworkReply> reply;
    };
    auto state = std::make_shared<State>();
    const QPointer<GeminiClient> self(this);
    const QString outputDir = getOutputDir();
    const QString apiKey = m_apiKey;
    QThreadPool::globalInstance()->start([self, state, r, callback, outputDir, apiKey] {
        QString error;
        const auto payload = buildImagePayload(r, &error);
        const QByteArray body = error.isEmpty() ? QJsonDocument(payload).toJson(QJsonDocument::Compact) : QByteArray();
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self, state, r, callback, outputDir, apiKey, error, body] {
            if (!self)
                return;
            if (!error.isEmpty()) {
                callback(false, {}, error);
                return;
            }
            if (state->cancelled) {
                callback(false, {}, "Cancelled");
                return;
            }
            QNetworkRequest req(QUrl("https://generativelanguage.googleapis.com/v1beta/models/" + r.model +
                                     ":generateContent"));
            req.setRawHeader("x-goog-api-key", apiKey.toUtf8());
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
            req.setTransferTimeout(180000);
            emit self->requestStarted("Image generation / editing");
            QNetworkReply *reply = self->m_nam.post(req, body);
            state->reply = reply;
            connect(reply, &QNetworkReply::finished, self.data(), [self, reply, callback, r, outputDir] {
                const QByteArray bytes = reply->readAll();
                const auto netError = reply->error();
                const QString netMessage = reply->errorString();
                reply->deleteLater();
                QThreadPool::globalInstance()->start([self, bytes, netError, netMessage, callback, r, outputDir] {
                    const auto obj = QJsonDocument::fromJson(bytes).object();
                    QString error, path;
                    bool ok = false;
                    if (netError != QNetworkReply::NoError) {
                        error = obj["error"].toObject()["message"].toString(netMessage);
                    } else {
                        for (const auto &candidate : obj["candidates"].toArray()) {
                            for (const auto &part : candidate.toObject()["content"].toObject()["parts"].toArray()) {
                                const auto p = part.toObject();
                                const auto data = p.contains("inlineData") ? p["inlineData"].toObject()
                                                                           : p["inline_data"].toObject();
                                const QByteArray raw = QByteArray::fromBase64(data["data"].toString().toLatin1());
                                QImage image = QImage::fromData(raw);
                                if (image.isNull())
                                    continue;
                                const auto extension = r.outputFormat.trimmed().toLower();
                                path = outputDir + "/image_" + QUuid::createUuid().toString(QUuid::WithoutBraces) +
                                       "." + extension;
                                if (ImageProcessing::saveResult(image, r, path, &error)) {
                                    ok = true;
                                    break;
                                }
                            }
                            if (ok)
                                break;
                        }
                        if (!ok && error.isEmpty())
                            error = "No valid image returned. " +
                                    obj["promptFeedback"].toObject()["blockReason"].toString();
                    }
                    if (!self)
                        return;
                    QMetaObject::invokeMethod(self.data(), [self, ok, path, error, callback] {
                        if (!self)
                            return;
                        emit self->requestFinished("Image generation / editing", ok);
                        callback(ok, ok ? path : QString(), ok ? QString() : error);
                    }, Qt::QueuedConnection);
                });
            });
        }, Qt::QueuedConnection);
    });
    return [state] {
        state->cancelled = true;
        if (state->reply && !state->reply->isFinished())
            state->reply->abort();
    };
}

} // namespace Services
