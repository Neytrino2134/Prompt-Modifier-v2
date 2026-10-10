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

void GeminiClient::enhancePrompt(const QString &inputPrompt, bool technicalPrompt,
                                 std::function<void(bool success, const QString &result)> callback) {
    if (!hasApiKey()) {
        LogService::instance().logWarning("Prompt", "API Key required for prompt enhancement");
        if (callback)
            callback(false, "API Key required");
        return;
    }

    emit requestStarted("Enhancing prompt with Gemini AI...");
    LogService::instance().logInfo("Prompt", QString("Enhancing prompt: '%1'").arg(inputPrompt.left(60)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/" + Models::textDefault(technicalPrompt) + ":generateContent?key=" +
             m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QString systemInstruction =
        technicalPrompt
            ? "You are a technical prompt architect for generative AI. Transform the user input into a "
              "high-precision, dense technical specification (composition, physical lighting, camera optics, "
              "render engine). Output only the final prompt string, no markdown."
            : "You are an expert prompt engineer for photorealistic & artistic AI image generators. Expand "
              "the user's concepts with rich sensory details, lighting, atmosphere, style, and cinematic "
              "mood. Output only the prompt text.";

    QJsonObject root;
    QJsonObject sysObj;
    QJsonArray sysParts;
    QJsonObject sysPart;
    sysPart["text"] = systemInstruction;
    sysParts.append(sysPart);
    sysObj["parts"] = sysParts;
    root["systemInstruction"] = sysObj;

    QJsonArray contents;
    QJsonObject contentObj;
    QJsonArray parts;
    QJsonObject partObj;
    partObj["text"] = "Concepts to enhance: " + inputPrompt;
    parts.append(partObj);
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
            emit requestFinished("Prompt enhancement", true);
            LogService::instance().logSuccess(
                "Prompt", QString("Enhanced prompt generated (%1 chars)").arg(text.length()), text);
            if (callback)
                callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Prompt enhancement", false);
            LogService::instance().logError("Prompt", "Enhancement failed: " + err);
            if (callback)
                callback(false, err);
        }
    });
}

void GeminiClient::translateToPrompt(const QString &sourceText, const QString &targetLang,
                                     std::function<void(bool success, const QString &result)> callback) {
    if (!hasApiKey()) {
        LogService::instance().logWarning("Translator", "API Key required for translation");
        if (callback)
            callback(false, "API Key required");
        return;
    }

    emit requestStarted("Translating prompt...");
    LogService::instance().logInfo(
        "Translator", QString("Translating text to %1: '%2'").arg(targetLang, sourceText.left(60)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/" + Models::textDefault() + ":generateContent?key=" +
             m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QString sysPrompt = QString("Translate the text into natural, high-aesthetic %1 AI image generation "
                                "keywords. Output only the translation.")
                            .arg(targetLang);

    QJsonObject root;
    QJsonObject sysObj;
    QJsonArray sysParts;
    QJsonObject sysPart;
    sysPart["text"] = sysPrompt;
    sysParts.append(sysPart);
    sysObj["parts"] = sysParts;
    root["systemInstruction"] = sysObj;

    QJsonArray contents;
    QJsonObject contentObj;
    QJsonArray parts;
    QJsonObject partObj;
    partObj["text"] = sourceText;
    parts.append(partObj);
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
            emit requestFinished("Prompt translation", true);
            LogService::instance().logSuccess("Translator", "Translation completed", text);
            if (callback)
                callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Prompt translation", false);
            LogService::instance().logError("Translator", "Translation failed: " + err);
            if (callback)
                callback(false, err);
        }
    });
}

void GeminiClient::analyzePromptStructure(const QString &prompt, bool softPrompt,
                                          std::function<void(bool success, const QString &result)> callback) {
    if (!hasApiKey()) {
        LogService::instance().logWarning("PromptAnalyzer", "API Key required for prompt analysis");
        if (callback)
            callback(false, "API Key required");
        return;
    }

    emit requestStarted("Analyzing prompt structure...");
    LogService::instance().logInfo("PromptAnalyzer", QString("Analyzing: '%1'").arg(prompt.left(60)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/" + Models::textDefault() + ":generateContent?key=" +
             m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QString sysPrompt =
        softPrompt
            ? "Analyze this AI generation prompt and break it down into poetic, artistic, and atmospheric "
              "elements: environment, characters, action, emotion, style. Provide recommendations."
            : "Analyze this image generation prompt and provide a structured JSON breakdown containing: "
              "environment (string), characters (array of strings), action (string), emotion (string), style "
              "(string), estimated_tokens (number), and recommendations (string).";

    QJsonObject root;
    QJsonObject sysObj;
    QJsonArray sysParts;
    QJsonObject sysPart;
    sysPart["text"] = sysPrompt;
    sysParts.append(sysPart);
    sysObj["parts"] = sysParts;
    root["systemInstruction"] = sysObj;

    QJsonArray contents;
    QJsonObject contentObj;
    QJsonArray parts;
    QJsonObject partObj;
    partObj["text"] = prompt;
    parts.append(partObj);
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
            emit requestFinished("Prompt analysis", true);
            LogService::instance().logSuccess("PromptAnalyzer", "Analysis completed", text);
            if (callback)
                callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Prompt analysis", false);
            LogService::instance().logError("PromptAnalyzer", "Analysis failed: " + err);
            if (callback)
                callback(false, err);
        }
    });
}

void GeminiClient::sanitizePrompt(const QString &prompt,
                                  std::function<void(bool success, const QString &result)> callback) {
    if (!hasApiKey()) {
        LogService::instance().logWarning("PromptSanitizer", "API Key required for prompt sanitization");
        if (callback)
            callback(false, "API Key required");
        return;
    }

    emit requestStarted("Sanitizing prompt for policy compliance...");
    LogService::instance().logInfo("PromptSanitizer",
                                   QString("Sanitizing prompt: '%1'").arg(prompt.left(60)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/" + Models::textDefault() + ":generateContent?key=" +
             m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QString sysPrompt =
        "You are a prompt safety expert. Rewrite the user's prompt to be safer for image generation policies "
        "while preserving artistic intent. Replace age-specific terms (teenager, child) with neutral terms "
        "(young person, figure). Remove unsafe, banned, or policy-violating terms. Output only the sanitized "
        "prompt string without extra commentary.";

    QJsonObject root;
    QJsonObject sysObj;
    QJsonArray sysParts;
    QJsonObject sysPart;
    sysPart["text"] = sysPrompt;
    sysParts.append(sysPart);
    sysObj["parts"] = sysParts;
    root["systemInstruction"] = sysObj;

    QJsonArray contents;
    QJsonObject contentObj;
    QJsonArray parts;
    QJsonObject partObj;
    partObj["text"] = prompt;
    parts.append(partObj);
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
            emit requestFinished("Prompt sanitization", true);
            LogService::instance().logSuccess("PromptSanitizer", "Sanitized prompt produced", text);
            if (callback)
                callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Prompt sanitization", false);
            LogService::instance().logError("PromptSanitizer", "Sanitization failed: " + err);
            if (callback)
                callback(false, err);
        }
    });
}

} // namespace Services
