#include "ModelCatalog.h"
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

void GeminiClient::analyzeImage(const QString &imagePath, const QString &instruction,
                                std::function<void(bool success, const QString &result)> callback, bool proModel) {
    if (!hasApiKey()) {
        if (callback)
            callback(false, "API Key required");
        return;
    }

    QString mimeType;
    QString base64Img = imageToBase64(imagePath, &mimeType);
    if (base64Img.isEmpty()) {
        if (callback)
            callback(false, "Failed to load image file");
        return;
    }

    emit requestStarted("Analyzing image with Gemini Vision...");
    LogService::instance().logInfo("Vision",
                                   QString("Analyzing image: %1").arg(QFileInfo(imagePath).fileName()));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/" + Models::textDefault(proModel) + ":generateContent?key=" +
             m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject root;
    QJsonArray contents;
    QJsonObject contentObj;
    QJsonArray parts;

    // Image part
    QJsonObject imgPart;
    QJsonObject inlineData;
    inlineData["mimeType"] = mimeType;
    inlineData["data"] = base64Img;
    imgPart["inlineData"] = inlineData;
    parts.append(imgPart);

    // Text query part
    QJsonObject textPart;
    textPart["text"] = instruction.isEmpty()
                           ? "Describe this image in detailed generative prompt tokens (subject, clothing, "
                             "art style, environment, lighting, colors)."
                           : instruction;
    parts.append(textPart);

    contentObj["parts"] = parts;
    contents.append(contentObj);
    root["contents"] = contents;

    QNetworkReply *reply = m_nam.post(req, QJsonDocument(root).toJson());
    connect(reply, &QNetworkReply::finished, [this, reply, callback]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QString text;
            QJsonArray candidates = doc.object()["candidates"].toArray();
            if (!candidates.isEmpty()) {
                QJsonArray partsArr = candidates[0].toObject()["content"].toObject()["parts"].toArray();
                if (!partsArr.isEmpty()) {
                    text = partsArr[0].toObject()["text"].toString().trimmed();
                }
            }
            emit requestFinished("Image analysis", true);
            LogService::instance().logSuccess("Vision", "Image analysis complete", text);
            if (callback)
                callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Image analysis", false);
            LogService::instance().logError("Vision", "Image analysis failed: " + err);
            if (callback)
                callback(false, err);
        }
    });
}

void GeminiClient::sendChatMessage(const QString &userMessage, const QString &systemInstruction,
                                   std::function<void(bool success, const QString &result)> callback) {
    if (!hasApiKey()) {
        if (callback)
            callback(false, "API Key required");
        return;
    }

    LogService::instance().logInfo("Chat", QString("Sending chat message: '%1'").arg(userMessage.left(50)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/" + Models::textDefault() + ":generateContent?key=" +
             m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject root;
    if (!systemInstruction.isEmpty()) {
        QJsonObject sysObj;
        QJsonArray sysParts;
        QJsonObject sysPart;
        sysPart["text"] = systemInstruction;
        sysParts.append(sysPart);
        sysObj["parts"] = sysParts;
        root["systemInstruction"] = sysObj;
    }

    QJsonArray contents;
    QJsonObject contentObj;
    QJsonArray parts;
    QJsonObject partObj;
    partObj["text"] = userMessage;
    parts.append(partObj);
    contentObj["parts"] = parts;
    contents.append(contentObj);
    root["contents"] = contents;

    QNetworkReply *reply = m_nam.post(req, QJsonDocument(root).toJson());
    connect(reply, &QNetworkReply::finished, [reply, callback]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QString text;
            QJsonArray candidates = doc.object()["candidates"].toArray();
            if (!candidates.isEmpty()) {
                QJsonArray partsArr = candidates[0].toObject()["content"].toObject()["parts"].toArray();
                if (!partsArr.isEmpty()) {
                    text = partsArr[0].toObject()["text"].toString().trimmed();
                }
            }
            LogService::instance().logSuccess("Chat", "Chat response received");
            if (callback)
                callback(true, text);
        } else {
            QString err = reply->errorString();
            LogService::instance().logError("Chat", "Chat request failed: " + err);
            if (callback)
                callback(false, err);
        }
    });
}

} // namespace Services
