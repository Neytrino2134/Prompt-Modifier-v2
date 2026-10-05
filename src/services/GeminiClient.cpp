#include "GeminiClient.h"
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

void GeminiClient::analyzePromptStructure(
    const QString& prompt,
    bool softPrompt,
    std::function<void(bool success, const QString& result)> callback
) {
    if (!hasApiKey()) {
        LogService::instance().logWarning("PromptAnalyzer", "API Key required for prompt analysis");
        if (callback) callback(false, "API Key required");
        return;
    }

    emit requestStarted("Analyzing prompt structure...");
    LogService::instance().logInfo("PromptAnalyzer", QString("Analyzing: '%1'").arg(prompt.left(60)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent?key=" + m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QString sysPrompt = softPrompt
        ? "Analyze this AI generation prompt and break it down into poetic, artistic, and atmospheric elements: environment, characters, action, emotion, style. Provide recommendations."
        : "Analyze this image generation prompt and provide a structured JSON breakdown containing: environment (string), characters (array of strings), action (string), emotion (string), style (string), estimated_tokens (number), and recommendations (string).";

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
            emit requestFinished("Prompt analysis", true);
            LogService::instance().logSuccess("PromptAnalyzer", "Analysis completed", text);
            if (callback) callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Prompt analysis", false);
            LogService::instance().logError("PromptAnalyzer", "Analysis failed: " + err);
            if (callback) callback(false, err);
        }
    });
}

void GeminiClient::sanitizePrompt(
    const QString& prompt,
    std::function<void(bool success, const QString& result)> callback
) {
    if (!hasApiKey()) {
        LogService::instance().logWarning("PromptSanitizer", "API Key required for prompt sanitization");
        if (callback) callback(false, "API Key required");
        return;
    }

    emit requestStarted("Sanitizing prompt for policy compliance...");
    LogService::instance().logInfo("PromptSanitizer", QString("Sanitizing prompt: '%1'").arg(prompt.left(60)));

    QUrl url("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent?key=" + m_apiKey);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QString sysPrompt = "You are a prompt safety expert. Rewrite the user's prompt to be safer for image generation policies while preserving artistic intent. Replace age-specific terms (teenager, child) with neutral terms (young person, figure). Remove unsafe, banned, or policy-violating terms. Output only the sanitized prompt string without extra commentary.";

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
            emit requestFinished("Prompt sanitization", true);
            LogService::instance().logSuccess("PromptSanitizer", "Sanitized prompt produced", text);
            if (callback) callback(true, text);
        } else {
            QString err = reply->errorString();
            emit requestFinished("Prompt sanitization", false);
            LogService::instance().logError("PromptSanitizer", "Sanitization failed: " + err);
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

void GeminiClient::generateImage(const QString& prompt, const QString& model,
    const QString& aspectRatio, const QString& resolution, GenerationQueue::Done callback) {
    ImageRequest r; r.prompt=prompt; r.model=model; r.aspectRatio=aspectRatio; r.resolution=resolution;
    submitImage(r,std::move(callback));
}

void GeminiClient::editImage(const QString& source, const QString& reference,
    const QString& prompt, const QString& ratio, const QString& resolution, bool outpaint,
    GenerationQueue::Done callback) {
    ImageRequest r; r.prompt=prompt; r.images<<source;
    if(!reference.isEmpty()) r.images<<reference;
    r.aspectRatio=ratio; r.resolution=resolution; r.outpaint=outpaint;
    submitImage(r,std::move(callback));
}

QJsonObject GeminiClient::buildImagePayload(const ImageRequest& r, QString* error) {
    auto fail=[error](const QString& message) { if(error) *error=message; return QJsonObject{}; };
    if(error) error->clear();
    if(r.prompt.trimmed().isEmpty()) return fail("Image prompt cannot be empty.");
    if(r.images.size()>14) return fail("Too many reference images (maximum 14).");
    QJsonArray parts;
    QSize primarySize;
    auto appendImage=[&parts,&r,&primarySize](const QString& path,bool mask=false) {
        QImage image(path);
        if(image.isNull()) return false;
        if(mask && image.size()!=primarySize)return false;
        if(!mask && primarySize.isEmpty())primarySize=image.size();
        if(r.fitImages)image=ImageProcessing::fitAspect(image,r.aspectRatio,mask);
        if(image.isNull())return false;
        QByteArray bytes; QBuffer buffer(&bytes); buffer.open(QIODevice::WriteOnly);
        if(!image.save(&buffer,"PNG")) return false;
        parts.append(QJsonObject{{"inlineData",QJsonObject{{"mimeType","image/png"},{"data",QString::fromLatin1(bytes.toBase64())}}}});
        return true;
    };
    for(const auto& path:r.images) if(!appendImage(path)) return fail("Cannot decode reference image: "+path);
    QString prompt=r.prompt;
    if(!r.maskPath.isEmpty()) {
        if(r.images.isEmpty()) return fail("A mask requires a source image.");
        parts.append(QJsonObject{{"text","The next image is an edit selection mask, not a style reference. White marks the editable region; black marks areas to preserve. Apply the requested change only inside the white region."}});
        if(!appendImage(r.maskPath,true)) return fail("Mask must be readable and match source image dimensions: "+r.maskPath);
    }
    if(r.outpaint) {
        if(r.outpaintPrompt.isEmpty())prompt+=" Expand the canvas seamlessly preserving the original subject and lighting.";
        else {prompt=r.outpaintPrompt;prompt.replace("{main_prompt}",r.prompt);}
    }
    parts.append(QJsonObject{{"text",prompt}});
    QJsonObject config{{"responseModalities",QJsonArray{"TEXT","IMAGE"}}};
    QJsonObject imageConfig;
    if(!r.aspectRatio.isEmpty() && r.aspectRatio!="Auto" && r.aspectRatio!="auto") imageConfig["aspectRatio"]=r.aspectRatio;
    // Flash 2.5 supports aspect ratio, but not configurable imageSize.
    if(!r.resolution.isEmpty() && !r.model.contains("2.5-flash-image")) imageConfig["imageSize"]=r.resolution;
    if(!imageConfig.isEmpty()) config["imageConfig"]=imageConfig;
    return {{"contents",QJsonArray{QJsonObject{{"role","user"},{"parts",parts}}}}, {"generationConfig",config}};
}

QString GeminiClient::submitImage(const ImageRequest& request, GenerationQueue::Done callback) {
    ImageRequest r=request;
    if(r.model.isEmpty() || r.model=="imagen-3.0-generate-002") r.model="gemini-2.5-flash-image";
    GenerationTask t; t.node=r.nodeTitle; t.model=r.model; t.prompt=r.prompt;
    t.owner=r.owner;t.frame=r.frame;t.generationToken=r.generationToken;
    t.kind=r.images.isEmpty()?"Image generation":(!r.maskPath.isEmpty()?"Masked editing":"Image editing");
    return GenerationQueue::instance().enqueue(t,[this,r](GenerationQueue::Done done) {
        return dispatchImage(r,std::move(done));
    },std::move(callback));
}

GenerationQueue::Cancel GeminiClient::dispatchImage(const ImageRequest& r, GenerationQueue::Done callback) {
    if(!hasApiKey()) { callback(false,{},"Gemini API key is required."); return {}; }
    QString error; const auto payload=buildImagePayload(r,&error);
    if(!error.isEmpty()) { callback(false,{},error); return {}; }
    if(!QRegularExpression("^[a-zA-Z0-9._-]+$").match(r.model).hasMatch()) {
        callback(false,{},"Invalid model identifier."); return {};
    }
    QNetworkRequest req(QUrl("https://generativelanguage.googleapis.com/v1beta/models/"+r.model+":generateContent"));
    req.setRawHeader("x-goog-api-key",m_apiKey.toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    req.setTransferTimeout(180000);
    emit requestStarted("Image generation / editing");
    QNetworkReply* reply=m_nam.post(req,QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply,&QNetworkReply::finished,this,[this,reply,callback,r] {
        const QByteArray bytes=reply->readAll(); const auto doc=QJsonDocument::fromJson(bytes);
        const auto obj=doc.object(); reply->deleteLater();
        QString error;
        if(reply->error()!=QNetworkReply::NoError) {
            error=obj["error"].toObject()["message"].toString(reply->errorString());
        } else {
            for(const auto& candidate:obj["candidates"].toArray()) {
                for(const auto& part:candidate.toObject()["content"].toObject()["parts"].toArray()) {
                    const auto p=part.toObject(); const auto data=p.contains("inlineData")?p["inlineData"].toObject():p["inline_data"].toObject();
                    const QByteArray raw=QByteArray::fromBase64(data["data"].toString().toLatin1());
                    QImage image=QImage::fromData(raw);
                    if(image.isNull()) continue;
                    const QString path=getOutputDir()+"/image_"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";
                    if(ImageProcessing::saveResult(image,r,path,&error)) {
                        emit requestFinished("Image generation / editing",true); callback(true,path,{}); return;
                    }
                }
            }
            if(error.isEmpty()) error="No valid image returned. "+obj["promptFeedback"].toObject()["blockReason"].toString();
        }
        emit requestFinished("Image generation / editing",false); callback(false,{},error);
    });
    QPointer<QNetworkReply> guard(reply);
    return [guard] { if(guard && !guard->isFinished()) guard->abort(); };
}
} // namespace Services
