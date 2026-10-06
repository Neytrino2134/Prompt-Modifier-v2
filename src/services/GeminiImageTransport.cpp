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
    QString error;
    const auto payload = buildImagePayload(r, &error);
    if (!error.isEmpty()) {
        callback(false, {}, error);
        return {};
    }
    if (!QRegularExpression("^[a-zA-Z0-9._-]+$").match(r.model).hasMatch()) {
        callback(false, {}, "Invalid model identifier.");
        return {};
    }
    QNetworkRequest req(
        QUrl("https://generativelanguage.googleapis.com/v1beta/models/" + r.model + ":generateContent"));
    req.setRawHeader("x-goog-api-key", m_apiKey.toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setTransferTimeout(180000);
    emit requestStarted("Image generation / editing");
    QNetworkReply *reply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback, r] {
        const QByteArray bytes = reply->readAll();
        const auto doc = QJsonDocument::fromJson(bytes);
        const auto obj = doc.object();
        reply->deleteLater();
        QString error;
        if (reply->error() != QNetworkReply::NoError) {
            error = obj["error"].toObject()["message"].toString(reply->errorString());
        } else {
            for (const auto &candidate : obj["candidates"].toArray()) {
                for (const auto &part : candidate.toObject()["content"].toObject()["parts"].toArray()) {
                    const auto p = part.toObject();
                    const auto data =
                        p.contains("inlineData") ? p["inlineData"].toObject() : p["inline_data"].toObject();
                    const QByteArray raw = QByteArray::fromBase64(data["data"].toString().toLatin1());
                    QImage image = QImage::fromData(raw);
                    if (image.isNull())
                        continue;
                    const auto extension = r.outputFormat.trimmed().toLower();
                    const QString path = getOutputDir() + "/image_" +
                                         QUuid::createUuid().toString(QUuid::WithoutBraces) + "." + extension;
                    if (ImageProcessing::saveResult(image, r, path, &error)) {
                        emit requestFinished("Image generation / editing", true);
                        callback(true, path, {});
                        return;
                    }
                }
            }
            if (error.isEmpty())
                error =
                    "No valid image returned. " + obj["promptFeedback"].toObject()["blockReason"].toString();
        }
        emit requestFinished("Image generation / editing", false);
        callback(false, {}, error);
    });
    QPointer<QNetworkReply> guard(reply);
    return [guard] {
        if (guard && !guard->isFinished())
            guard->abort();
    };
}

} // namespace Services
