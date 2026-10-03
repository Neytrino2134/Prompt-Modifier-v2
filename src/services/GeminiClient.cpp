#include "GeminiClient.h"
#include "LogService.h"
#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QImage>
#include <QBuffer>
#include <QUrlQuery>

namespace Services {

GeminiClient& GeminiClient::instance() {
    static GeminiClient s_inst;
    return s_inst;
}

GeminiClient::GeminiClient(QObject* parent)
    : QObject(parent) {
    QSettings settings("PromptModifier2", "PromptModifierApp");
    m_apiKey = settings.value("gemini_api_key", "").toString();
}

void GeminiClient::setApiKey(const QString& apiKey) {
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

QString GeminiClient::imageToBase64(const QString& path, QString* outMimeType) const {
    if (path.isEmpty() || !QFile::exists(path)) return "";
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return "";
    QByteArray data = f.readAll();
    f.close();

    if (outMimeType) {
        QString ext = QFileInfo(path).suffix().toLower();
        if (ext == "jpg" || ext == "jpeg") *outMimeType = "image/jpeg";
        else if (ext == "webp") *outMimeType = "image/webp";
        else if (ext == "bmp") *outMimeType = "image/bmp";
        else *outMimeType = "image/png";
    }

    return QString::fromLatin1(data.toBase64());
}

void GeminiClient::testConnection(std::function<void(bool success, const QString& message)> callback) {
    if (!hasApiKey()) {
        QString msg = "API Key is missing. Please enter your Gemini API key.";
        LogService::instance().logWarning("API", msg);
        if (callback) callback(false, msg);
        return;
    }

    emit requestStarted("Testing Gemini API connection...");
    LogService::instance().logInfo("API", "Testing Gemini API connection...");

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent?key=" + m_apiKey);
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

    QNetworkReply* reply = m_nam.post(req, QJsonDocument(root).toJson());
    connect(reply, &QNetworkReply::finished, [this, reply, callback]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            emit requestFinished("Testing Gemini API connection", true);
            LogService::instance().logSuccess("API", "Successfully connected to Gemini API!");
            if (callback) callback(true, "Successfully connected to Gemini API!");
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
            if (callback) callback(false, "Connection error: " + err);
        }
    });
}

void GeminiClient::enhancePrompt(
    const QString& inputPrompt,
    bool technicalPrompt,
    std::function<void(bool success, const QString& result)> callback
) {
    if (!hasApiKey()) {
        LogService::instance().logWarning("Prompt", "API Key required for prompt enhancement");
        if (callback) callback(false, "API Key required");
        return;
    }

    emit requestStarted("Enhancing prompt with Gemini AI...");
    LogService::instance().logInfo("Prompt", QString("Enhancing prompt: '%1'").arg(inputPrompt.left(60)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent?key=" + m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QString systemInstruction = technicalPrompt
        ? "You are a technical prompt architect for generative AI. Transform the user input into a high-precision, dense technical specification (composition, physical lighting, camera optics, render engine). Output only the final prompt string, no markdown."
        : "You are an expert prompt engineer for photorealistic & artistic AI image generators. Expand the user's concepts with rich sensory details, lighting, atmosphere, style, and cinematic mood. Output only the prompt text.";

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

    QNetworkReply* reply = m_nam.post(req, QJsonDocument(root).toJson());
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
            LogService::instance().logSuccess("Prompt", QString("Enhanced prompt generated (%1 chars)").arg(text.length()), text);
            if (callback) callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Prompt enhancement", false);
            LogService::instance().logError("Prompt", "Enhancement failed: " + err);
            if (callback) callback(false, err);
        }
    });
}

void GeminiClient::translateToPrompt(
    const QString& sourceText,
    const QString& targetLang,
    std::function<void(bool success, const QString& result)> callback
) {
    if (!hasApiKey()) {
        LogService::instance().logWarning("Translator", "API Key required for translation");
        if (callback) callback(false, "API Key required");
        return;
    }

    emit requestStarted("Translating prompt...");
    LogService::instance().logInfo("Translator", QString("Translating text to %1: '%2'").arg(targetLang, sourceText.left(60)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent?key=" + m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QString sysPrompt = QString("Translate the text into natural, high-aesthetic %1 AI image generation keywords. Output only the translation.").arg(targetLang);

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

    QNetworkReply* reply = m_nam.post(req, QJsonDocument(root).toJson());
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
            if (callback) callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Prompt translation", false);
            LogService::instance().logError("Translator", "Translation failed: " + err);
            if (callback) callback(false, err);
        }
    });
}

void GeminiClient::analyzeImage(
    const QString& imagePath,
    const QString& instruction,
    std::function<void(bool success, const QString& result)> callback
) {
    if (!hasApiKey()) {
        if (callback) callback(false, "API Key required");
        return;
    }

    QString mimeType;
    QString base64Img = imageToBase64(imagePath, &mimeType);
    if (base64Img.isEmpty()) {
        if (callback) callback(false, "Failed to load image file");
        return;
    }

    emit requestStarted("Analyzing image with Gemini Vision...");
    LogService::instance().logInfo("Vision", QString("Analyzing image: %1").arg(QFileInfo(imagePath).fileName()));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent?key=" + m_apiKey);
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
        ? "Describe this image in detailed generative prompt tokens (subject, clothing, art style, environment, lighting, colors)."
        : instruction;
    parts.append(textPart);

    contentObj["parts"] = parts;
    contents.append(contentObj);
    root["contents"] = contents;

    QNetworkReply* reply = m_nam.post(req, QJsonDocument(root).toJson());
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
            if (callback) callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Image analysis", false);
            LogService::instance().logError("Vision", "Image analysis failed: " + err);
            if (callback) callback(false, err);
        }
    });
}

void GeminiClient::sendChatMessage(
    const QString& userMessage,
    const QString& systemInstruction,
    std::function<void(bool success, const QString& result)> callback
) {
    if (!hasApiKey()) {
        if (callback) callback(false, "API Key required");
        return;
    }

    LogService::instance().logInfo("Chat", QString("Sending chat message: '%1'").arg(userMessage.left(50)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent?key=" + m_apiKey);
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

    QNetworkReply* reply = m_nam.post(req, QJsonDocument(root).toJson());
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
            if (callback) callback(true, text);
        } else {
            QString err = reply->errorString();
            LogService::instance().logError("Chat", "Chat request failed: " + err);
            if (callback) callback(false, err);
        }
    });
}

void GeminiClient::generateImage(
    const QString& prompt,
    const QString& model,
    const QString& aspectRatio,
    const QString& resolution,
    std::function<void(bool success, const QString& savedImagePath, const QString& errorMsg)> callback
) {
    if (!hasApiKey()) {
        QString err = "Gemini API key is required. Please set it in Settings.";
        LogService::instance().logWarning("Image Gen", err);
        if (callback) callback(false, "", err);
        return;
    }

    if (prompt.trimmed().isEmpty()) {
        QString err = "Prompt cannot be empty for image generation.";
        LogService::instance().logWarning("Image Gen", err);
        if (callback) callback(false, "", err);
        return;
    }

    // Format aspect ratio: 1:1, 16:9, 9:16, 4:3, 3:4, 21:9
    QString ar = aspectRatio;
    if (ar.contains("16:9")) ar = "16:9";
    else if (ar.contains("9:16")) ar = "9:16";
    else if (ar.contains("4:3")) ar = "4:3";
    else if (ar.contains("3:4")) ar = "3:4";
    else if (ar.contains("21:9")) ar = "21:9";
    else ar = "1:1";

    // Determine target model
    // Standard Gemini 2.5 Flash Image is the primary reliable model for Google AI Studio API keys
    QString targetModel = model.trimmed();
    if (targetModel.isEmpty() || targetModel == "imagen-3.0-generate-002") {
        targetModel = "gemini-2.5-flash-image";
    }

    emit requestStarted("Generating image via Gemini AI...");
    LogService::instance().logInfo("Image Gen", QString("Starting generation with model '%1' [AR: %2, Res: %3]: '%4'")
        .arg(targetModel, ar, resolution, prompt.left(70)));

    QUrl url(QString("https://generativelanguage.googleapis.com/v1beta/models/%1:generateContent?key=%2")
        .arg(targetModel, m_apiKey));

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject root;
    QJsonArray contents;
    QJsonObject contentObj;
    QJsonArray parts;
    QJsonObject partObj;
    partObj["text"] = prompt;
    parts.append(partObj);
    contentObj["parts"] = parts;
    contents.append(contentObj);
    root["contents"] = contents;

    QJsonObject genConfig;
    QJsonArray responseModalities;
    responseModalities.append("IMAGE");
    genConfig["responseModalities"] = responseModalities;

    QJsonObject imageConfig;
    imageConfig["aspectRatio"] = ar;
    if (!resolution.isEmpty()) {
        imageConfig["imageSize"] = resolution;
    }
    genConfig["imageConfig"] = imageConfig;
    root["generationConfig"] = genConfig;

    QNetworkReply* reply = m_nam.post(req, QJsonDocument(root).toJson());
    connect(reply, &QNetworkReply::finished, [this, reply, prompt, targetModel, callback]() {
        reply->deleteLater();
        QByteArray resData = reply->readAll();

        if (reply->error() == QNetworkReply::NoError) {
            QJsonDocument doc = QJsonDocument::fromJson(resData);
            QJsonArray candidates = doc.object()["candidates"].toArray();
            
            for (const auto& candVal : candidates) {
                QJsonObject candObj = candVal.toObject();
                QJsonArray partsArr = candObj["content"].toObject()["parts"].toArray();
                for (const auto& pVal : partsArr) {
                    QJsonObject pObj = pVal.toObject();
                    if (pObj.contains("inlineData")) {
                        QString b64 = pObj["inlineData"].toObject()["data"].toString();
                        if (!b64.isEmpty()) {
                            QByteArray imgBytes = QByteArray::fromBase64(b64.toLatin1());
                            QString savePath = QString("%1/generated_%2.png")
                                .arg(getOutputDir())
                                .arg(QDateTime::currentMSecsSinceEpoch());
                            
                            QFile out(savePath);
                            if (out.open(QIODevice::WriteOnly)) {
                                out.write(imgBytes);
                                out.close();
                                emit requestFinished("Image generation", true);
                                LogService::instance().logSuccess("Image Gen", QString("Image generated successfully! Saved to: %1 (%2 KB)")
                                    .arg(savePath).arg(imgBytes.size() / 1024));
                                if (callback) callback(true, savePath, "");
                                return;
                            }
                        }
                    }
                }
            }

            emit requestFinished("Image generation", false);
            QString err = "No image data returned in model response.";
            LogService::instance().logWarning("Image Gen", err, QString::fromUtf8(resData));
            if (callback) callback(false, "", err);
        } else {
            QString err = reply->errorString();
            if (!resData.isEmpty()) {
                QJsonDocument doc = QJsonDocument::fromJson(resData);
                if (doc.isObject() && doc.object().contains("error")) {
                    err = doc.object()["error"].toObject()["message"].toString();
                }
            }

            emit requestFinished("Image generation", false);
            LogService::instance().logError("Image Gen", QString("Image generation failed (%1): %2").arg(targetModel, err), QString::fromUtf8(resData));
            if (callback) callback(false, "", "Generation failed: " + err);
        }
    });
}

void GeminiClient::editImage(
    const QString& sourceImagePath,
    const QString& styleOrMaskPath,
    const QString& editPrompt,
    const QString& aspectRatio,
    const QString& resolution,
    bool outpaint,
    std::function<void(bool success, const QString& savedImagePath, const QString& errorMsg)> callback
) {
    if (!hasApiKey()) {
        if (callback) callback(false, "", "Gemini API key is required.");
        return;
    }

    QString mimeA;
    QString b64A = imageToBase64(sourceImagePath, &mimeA);
    if (b64A.isEmpty()) {
        if (callback) callback(false, "", "Source image (Slot A) is required for editing.");
        return;
    }

    emit requestStarted("AI Image Editing / Inpainting in progress...");
    LogService::instance().logInfo("Image Edit", QString("Editing image: '%1'").arg(editPrompt.left(60)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash-image:generateContent?key=" + m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject root;
    QJsonArray contents;
    QJsonObject contentObj;
    QJsonArray parts;

    // Slot A Part
    QJsonObject partA;
    QJsonObject inlineA;
    inlineA["mimeType"] = mimeA;
    inlineA["data"] = b64A;
    partA["inlineData"] = inlineA;
    parts.append(partA);

    // Slot B Part (Optional style/mask)
    if (!styleOrMaskPath.isEmpty()) {
        QString mimeB;
        QString b64B = imageToBase64(styleOrMaskPath, &mimeB);
        if (!b64B.isEmpty()) {
            QJsonObject partB;
            QJsonObject inlineB;
            inlineB["mimeType"] = mimeB;
            inlineB["data"] = b64B;
            partB["inlineData"] = inlineB;
            parts.append(partB);
        }
    }

    // Prompt Instruction Part
    QString fullPrompt = editPrompt;
    if (outpaint) {
        fullPrompt += " Expand the canvas boundaries outward seamlessly matching the scene background and lighting (outpainting).";
    }
    QJsonObject textPart;
    textPart["text"] = fullPrompt.isEmpty() ? "Modify and enhance image quality, preserve main subjects." : fullPrompt;
    parts.append(textPart);

    contentObj["parts"] = parts;
    contents.append(contentObj);
    root["contents"] = contents;

    // Generation Config requesting image output
    QJsonObject genConfig;
    QJsonArray responseModalities;
    responseModalities.append("IMAGE");
    genConfig["responseModalities"] = responseModalities;
    root["generationConfig"] = genConfig;

    QNetworkReply* reply = m_nam.post(req, QJsonDocument(root).toJson());
    connect(reply, &QNetworkReply::finished, [this, reply, callback]() {
        reply->deleteLater();
        QByteArray resData = reply->readAll();

        if (reply->error() == QNetworkReply::NoError) {
            QJsonDocument doc = QJsonDocument::fromJson(resData);
            QJsonArray candidates = doc.object()["candidates"].toArray();
            if (!candidates.isEmpty()) {
                QJsonArray partsArr = candidates[0].toObject()["content"].toObject()["parts"].toArray();
                for (const auto& pVal : partsArr) {
                    QJsonObject pObj = pVal.toObject();
                    if (pObj.contains("inlineData")) {
                        QString b64 = pObj["inlineData"].toObject()["data"].toString();
                        if (!b64.isEmpty()) {
                            QByteArray imgBytes = QByteArray::fromBase64(b64.toLatin1());
                            QString savePath = QString("%1/edited_%2.png")
                                .arg(getOutputDir())
                                .arg(QDateTime::currentMSecsSinceEpoch());
                            
                            QFile out(savePath);
                            if (out.open(QIODevice::WriteOnly)) {
                                out.write(imgBytes);
                                out.close();
                                emit requestFinished("Image editing", true);
                                LogService::instance().logSuccess("Image Edit", QString("Edited image saved: %1").arg(savePath));
                                if (callback) callback(true, savePath, "");
                                return;
                            }
                        }
                    }
                }
            }
            emit requestFinished("Image editing", false);
            LogService::instance().logWarning("Image Edit", "No edited image returned by the model.");
            if (callback) callback(false, "", "No edited image returned by the model.");
        } else {
            QString err = reply->errorString();
            if (!resData.isEmpty()) {
                QJsonDocument doc = QJsonDocument::fromJson(resData);
                if (doc.isObject() && doc.object().contains("error")) {
                    err = doc.object()["error"].toObject()["message"].toString();
                }
            }
            emit requestFinished("Image editing", false);
            LogService::instance().logError("Image Edit", "Edit failed: " + err, QString::fromUtf8(resData));
            if (callback) callback(false, "", "Edit failed: " + err);
        }
    });
}

} // namespace Services
