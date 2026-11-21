#include "GeminiChatService.h"
#include "GeminiClient.h"
#include "LogService.h"
#include "canvas/CanvasScene.h"
#include "canvas/NodeEntity.h"
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSettings>
#include <QPointer>
#include <QThreadPool>
#include <QRegularExpression>
#include <algorithm>
#include "ModelCatalog.h"

namespace Services {

GeminiChatService& GeminiChatService::instance() {
    static GeminiChatService s_instance;
    return s_instance;
}

GeminiChatService::GeminiChatService(QObject* parent)
    : QObject(parent)
{
}

namespace {
// Loads one stored chat image (file path or "data:image/...;base64,...") as mime type + base64.
bool loadChatImage(const std::string& imgData, QString& mimeType, QString& b64) {
    mimeType = "image/png";
    if (imgData.rfind("data:", 0) == 0) {
        const auto commaPos = imgData.find(',');
        if (commaPos == std::string::npos) return false;
        const auto semiPos = imgData.find(';');
        if (semiPos != std::string::npos && semiPos > 5) mimeType = QString::fromStdString(imgData.substr(5, semiPos - 5));
        b64 = QString::fromStdString(imgData.substr(commaPos + 1));
    } else if (QFile::exists(QString::fromStdString(imgData))) {
        QFile file(QString::fromStdString(imgData));
        if (!file.open(QIODevice::ReadOnly)) return false;
        b64 = QString::fromLatin1(file.readAll().toBase64());
        const auto lower = QString::fromStdString(imgData).toLower();
        if (lower.endsWith(".jpg") || lower.endsWith(".jpeg")) mimeType = "image/jpeg";
        else if (lower.endsWith(".webp")) mimeType = "image/webp";
    }
    return !b64.isEmpty();
}
bool isAssistant(const Core::Chat::ChatMessage& msg) { return msg.role == "model" || msg.role == "assistant"; }
} // namespace

QJsonObject GeminiChatService::buildChatPayload(const Core::Chat::ChatNodeState& state) const {
    QJsonObject root;

    // 1. System instruction
    const std::string sysPrompt = state.getSystemInstruction();
    if (!sysPrompt.empty()) {
        root["systemInstruction"] = QJsonObject{{"parts", QJsonArray{QJsonObject{{"text", QString::fromStdString(sysPrompt)}}}}};
    }

    // 2. Contents (multi-turn conversation history)
    QJsonArray contents;
    for (const auto& msg : state.messages) {
        QJsonObject turnObj;
        turnObj["role"] = isAssistant(msg) ? "model" : "user";
        QJsonArray parts;
        if (!msg.content.empty()) parts.append(QJsonObject{{"text", QString::fromStdString(msg.content)}});
        for (const auto& imgData : msg.images) {
            QString mimeType, b64;
            if (loadChatImage(imgData, mimeType, b64))
                parts.append(QJsonObject{{"inlineData", QJsonObject{{"mimeType", mimeType}, {"data", b64}}}});
        }
        if (!parts.isEmpty()) {
            turnObj["parts"] = parts;
            contents.append(turnObj);
        }
    }
    root["contents"] = contents;

    // 3. Tools (Google Search grounding)
    if (state.useSearch) {
        root["tools"] = QJsonArray{QJsonObject{{"googleSearch", QJsonObject{}}}};
    }
    return root;
}

QJsonObject GeminiChatService::buildOpenAiPayload(const Core::Chat::ChatNodeState& state, const QString& model) const {
    QJsonObject root;
    root["model"] = model;
    root["store"] = false; // the node keeps its own history; nothing is retained on the provider side
    const std::string sysPrompt = state.getSystemInstruction();
    if (!sysPrompt.empty()) root["instructions"] = QString::fromStdString(sysPrompt);

    QJsonArray input;
    for (const auto& msg : state.messages) {
        const bool assistant = isAssistant(msg);
        QJsonArray content;
        if (!msg.content.empty())
            content.append(QJsonObject{{"type", assistant ? "output_text" : "input_text"}, {"text", QString::fromStdString(msg.content)}});
        if (!assistant) { // images are only valid in user turns of the Responses API
            for (const auto& imgData : msg.images) {
                QString mimeType, b64;
                if (loadChatImage(imgData, mimeType, b64))
                    content.append(QJsonObject{{"type", "input_image"}, {"image_url", "data:" + mimeType + ";base64," + b64}});
            }
        }
        if (!content.isEmpty())
            input.append(QJsonObject{{"role", assistant ? "assistant" : "user"}, {"content", content}});
    }
    root["input"] = input;
    if (state.useSearch) root["tools"] = QJsonArray{QJsonObject{{"type", "web_search"}}};
    return root;
}

bool GeminiChatService::parseChatResponse(const QJsonObject& responseObj, Core::Chat::ChatNodeState& state, QString* errorMsg) const {
    if (responseObj.contains("error")) {
        if (errorMsg) *errorMsg = responseObj["error"].toObject()["message"].toString("Unknown Gemini API error");
        return false;
    }

    QJsonArray candidates = responseObj["candidates"].toArray();
    if (candidates.isEmpty()) {
        if (errorMsg) *errorMsg = "No candidates returned by Gemini API";
        return false;
    }

    QJsonObject firstCandidate = candidates[0].toObject();
    QJsonArray partsArr = firstCandidate["content"].toObject()["parts"].toArray();

    QString modelText;
    for (const auto& pVal : partsArr) {
        QJsonObject pObj = pVal.toObject();
        if (pObj.contains("text") && !pObj["thought"].toBool()) modelText += pObj["text"].toString();
    }

    Core::Chat::ChatMessage assistantMsg;
    assistantMsg.role = "model";
    assistantMsg.content = modelText.toStdString();
    assistantMsg.model = state.getResolvedModelName();

    // Parse grounding metadata
    if (firstCandidate.contains("groundingMetadata")) {
        QJsonArray chunks = firstCandidate["groundingMetadata"].toObject()["groundingChunks"].toArray();
        for (const auto& chVal : chunks) {
            QJsonObject web = chVal.toObject()["web"].toObject();
            QString uri = web["uri"].toString();
            QString title = web["title"].toString();
            if (!uri.isEmpty()) assistantMsg.groundingSources.push_back(uri.toStdString());
            else if (!title.isEmpty()) assistantMsg.groundingSources.push_back(title.toStdString());
        }
    }

    state.messages.push_back(assistantMsg);

    // Extract ```prompt ... ``` if present
    std::string promptBlock = Core::Chat::ChatNodeState::extractPromptBlock(assistantMsg.content);
    if (!promptBlock.empty()) state.lastPrompt = promptBlock;
    return true;
}

bool GeminiChatService::parseOpenAiResponse(const QJsonObject& responseObj, Core::Chat::ChatNodeState& state, const QString& model, QString* errorMsg) const {
    if (responseObj.contains("error") && responseObj["error"].isObject()) {
        if (errorMsg) *errorMsg = responseObj["error"].toObject()["message"].toString("Unknown OpenAI API error");
        return false;
    }
    if (responseObj["status"].toString() == "failed") {
        if (errorMsg) *errorMsg = responseObj["error"].toObject()["message"].toString("OpenAI response failed");
        return false;
    }

    QString text;
    std::vector<std::string> sources;
    for (const auto& itemValue : responseObj["output"].toArray()) {
        const auto item = itemValue.toObject();
        if (item["type"].toString() != "message") continue; // reasoning and web_search_call items carry no answer text
        for (const auto& partValue : item["content"].toArray()) {
            const auto part = partValue.toObject();
            const auto type = part["type"].toString();
            if (type == "output_text") {
                text += part["text"].toString();
                for (const auto& noteValue : part["annotations"].toArray()) {
                    const auto note = noteValue.toObject();
                    if (note["type"].toString() != "url_citation") continue;
                    const auto url = note["url"].toString(), title = note["title"].toString();
                    const auto source = (!url.isEmpty() ? url : title).toStdString();
                    if (!source.empty() && std::find(sources.begin(), sources.end(), source) == sources.end()) sources.push_back(source);
                }
            } else if (type == "refusal") {
                text += part["refusal"].toString();
            }
        }
    }
    if (text.isEmpty()) {
        if (errorMsg) *errorMsg = responseObj["incomplete_details"].toObject()["reason"].toString("No text returned by OpenAI API");
        return false;
    }

    Core::Chat::ChatMessage assistantMsg;
    assistantMsg.role = "model";
    assistantMsg.content = text.toStdString();
    assistantMsg.model = model.toStdString();
    assistantMsg.groundingSources = sources;
    state.messages.push_back(assistantMsg);
    const std::string promptBlock = Core::Chat::ChatNodeState::extractPromptBlock(assistantMsg.content);
    if (!promptBlock.empty()) state.lastPrompt = promptBlock;
    return true;
}

void GeminiChatService::sendChatTurn(
    Core::Chat::ChatNodeState state,
    std::function<void(bool success, const Core::Chat::ChatNodeState& updatedState, const QString& errorMsg)> callback
) {
    // The model for this turn follows the node's Flash / Pro choice and the models set in the app settings,
    // so a conversation can move between Google and OpenAI between two turns.
    const QString model = QString::fromStdString(state.getResolvedModelName());
    const bool openai = Models::isOpenAiText(model);
    const QString apiKey = openai ? QSettings("PromptModifier2", "PromptModifierApp").value("openai_api_key").toString().trimmed()
                                  : GeminiClient::instance().getApiKey();
    if (apiKey.isEmpty()) {
        if (callback) callback(false, state, openai ? "OpenAI API key is required. Add it in API Keys." : "Gemini API key is required. Set your API key in Settings.");
        return;
    }
    if (!QRegularExpression("^[a-zA-Z0-9._-]+$").match(model).hasMatch()) {
        if (callback) callback(false, state, "Invalid model identifier.");
        return;
    }

    LogService::instance().logInfo("AIChat", QString("Sending chat turn with %1 message(s) to %2 (search=%3)")
                                                .arg(state.messages.size()).arg(model).arg(state.useSearch ? "true" : "false"));

    // Images are encoded off the GUI thread; the request itself is started back on it.
    const QPointer<GeminiChatService> self(this);
    QThreadPool::globalInstance()->start([self, state, callback, model, openai, apiKey]() mutable {
        if (!self) return;
        const QByteArray body = QJsonDocument(openai ? self->buildOpenAiPayload(state, model) : self->buildChatPayload(state)).toJson(QJsonDocument::Compact);
        QMetaObject::invokeMethod(self.data(), [self, state, callback, model, openai, apiKey, body]() mutable {
            if (!self) return;
            QNetworkRequest req(openai ? QUrl("https://api.openai.com/v1/responses")
                                       : QUrl(QString("https://generativelanguage.googleapis.com/v1beta/models/%1:generateContent").arg(model)));
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
            if (openai) req.setRawHeader("Authorization", "Bearer " + apiKey.toUtf8());
            else req.setRawHeader("x-goog-api-key", apiKey.toUtf8());
            req.setTransferTimeout(300000);
            QNetworkReply* reply = self->m_nam.post(req, body);
            QObject::connect(reply, &QNetworkReply::finished, self.data(), [self, reply, state, callback, model, openai]() mutable {
                reply->deleteLater();
                const QByteArray bytes = reply->readAll();
                const QString provider = openai ? "OpenAI" : "Gemini";
                QJsonParseError parseErr;
                const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseErr);
                if (reply->error() != QNetworkReply::NoError) {
                    QString err = reply->errorString();
                    if (doc.isObject() && doc.object().contains("error")) err = doc.object()["error"].toObject()["message"].toString(err);
                    LogService::instance().logError("AIChat", "Request failed: " + err);
                    if (callback) callback(false, state, err);
                    return;
                }
                if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
                    const QString err = "Failed to parse " + provider + " response: " + parseErr.errorString();
                    LogService::instance().logError("AIChat", err);
                    if (callback) callback(false, state, err);
                    return;
                }
                QString parseError;
                const bool ok = openai ? self->parseOpenAiResponse(doc.object(), state, model, &parseError)
                                       : self->parseChatResponse(doc.object(), state, &parseError);
                if (ok) {
                    LogService::instance().logSuccess("AIChat", "Turn completed", QString::fromStdString(state.messages.back().content).left(80));
                    if (callback) callback(true, state, QString());
                } else {
                    LogService::instance().logError("AIChat", parseError);
                    if (callback) callback(false, state, parseError);
                }
            });
        }, Qt::QueuedConnection);
    });
}
void GeminiChatService::executeNodeChat(
    Canvas::CanvasScene& scene,
    Canvas::EntityId nodeId,
    std::function<void(bool success, const QString& errorMsg)> callback
) {
    auto ent = scene.getEntity(nodeId);
    auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
    if (!node) {
        if (callback) callback(false, "Node not found");
        return;
    }

    Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(*node);

    // If currentInput is empty, attempt to read from incoming connections
    if (state.currentInput.empty()) {
        for (const auto& [connId, conn] : scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == nodeId && conn->getToPortId() == "in_query") {
                auto srcEnt = scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    state.currentInput = srcNode->getContentText();
                    break;
                }
            }
        }
    }

    if (state.currentInput.empty() && state.attachments.empty()) {
        if (callback) callback(false, "Cannot send empty message without attachments");
        return;
    }

    // Append user message
    Core::Chat::ChatMessage userMsg;
    userMsg.role = "user";
    userMsg.content = state.currentInput;
    for (const auto& att : state.attachments) {
        if (!att.data.empty()) {
            userMsg.images.push_back(att.data);
        }
    }
    state.messages.push_back(userMsg);
    state.currentInput.clear();
    state.attachments.clear();

    // Mark generating and save immediate user turn
    node->setGenerating(true);
    state.saveToNode(*node);

    emit chatTurnStarted(nodeId);

    sendChatTurn(state, [this, nodeId, lifetime = scene.lifetime(), callback](bool success, const Core::Chat::ChatNodeState& updatedState, const QString& errorMsg) {
        if (lifetime.expired()) {
            if (callback) callback(false, "Scene expired");
            return;
        }

        // We find the node again
        // In CanvasScene or callback
        emit chatTurnFinished(nodeId, success, errorMsg);
        if (callback) callback(success, errorMsg);
    });
}

} // namespace Services

