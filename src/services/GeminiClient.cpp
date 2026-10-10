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

GeminiClient &GeminiClient::instance() {
    static GeminiClient s_inst;
    return s_inst;
}

GeminiClient::GeminiClient(QObject *parent) : QObject(parent) {
    QSettings settings("PromptModifier2", "PromptModifierApp");
    m_apiKey = settings.value("gemini_api_key", "").toString();
}

void GeminiClient::setApiKey(const QString &apiKey) {
    m_apiKey = apiKey.trimmed();
    QSettings settings("PromptModifier2", "PromptModifierApp");
    settings.setValue("gemini_api_key", m_apiKey);
    emit apiKeyChanged(m_apiKey);
    LogService::instance().logInfo("API", "Gemini API key updated");
}

QString GeminiClient::getApiKey() const {
    return m_apiKey;
}

bool GeminiClient::hasApiKey() const {
    return !m_apiKey.isEmpty();
}

QString GeminiClient::getOutputDir() const {
    QString outDir = QDir::homePath() + "/PromptModifier2/Outputs";
    QDir().mkpath(outDir);
    return outDir;
}

void GeminiClient::testConnection(std::function<void(bool success, const QString &message)> callback) {
    if (!hasApiKey()) {
        QString msg = "API Key is missing. Please enter your Gemini API key.";
        LogService::instance().logWarning("API", msg);
        if (callback)
            callback(false, msg);
        return;
    }

    emit requestStarted("Testing Gemini API connection...");
    LogService::instance().logInfo("API", "Testing Gemini API connection...");

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/" + Models::textDefault() + ":generateContent?key=" +
             m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject root;
    QJsonArray contents;
    QJsonObject contentObj;
    QJsonArray parts;
    QJsonObject partObj;
    partObj["text"] = "Ping. Reply with 'OK'.";
    parts.append(partObj);
    contentObj["parts"] = parts;
    contents.append(contentObj);
    root["contents"] = contents;

    QNetworkReply *reply = m_nam.post(req, QJsonDocument(root).toJson());
    connect(reply, &QNetworkReply::finished, [this, reply, callback]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            emit requestFinished("Testing Gemini API connection", true);
            LogService::instance().logSuccess("API", "Successfully connected to Gemini API!");
            if (callback)
                callback(true, "Successfully connected to Gemini API!");
        } else {
            QString err = reply->errorString();
            QByteArray res = reply->readAll();
            if (!res.isEmpty()) {
                QJsonDocument doc = QJsonDocument::fromJson(res);
                if (doc.isObject() && doc.object().contains("error")) {
                    err = doc.object()["error"].toObject()["message"].toString();
                }
            }
            emit requestFinished("Testing Gemini API connection", false);
            LogService::instance().logError("API", "Connection test failed: " + err);
            if (callback)
                callback(false, "Connection error: " + err);
        }
    });
}

} // namespace Services
