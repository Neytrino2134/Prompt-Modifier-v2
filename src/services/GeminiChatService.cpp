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

namespace Services {

GeminiChatService& GeminiChatService::instance() {
    static GeminiChatService s_instance;
    return s_instance;
}

GeminiChatService::GeminiChatService(QObject* parent)
    : QObject(parent)
{
}

QJsonObject GeminiChatService::buildChatPayload(const Core::Chat::ChatNodeState& state) const {
    QJsonObject root;

    // 1. System instruction
    std::string sysPrompt = state.getSystemInstruction();
    if (!sysPrompt.empty()) {
        QJsonObject sysObj;
        QJsonArray sysParts;
        QJsonObject sysPart;
        sysPart["text"] = QString::fromStdString(sysPrompt);
        sysParts.append(sysPart);
        sysObj["parts"] = sysParts;
        root["systemInstruction"] = sysObj;
    }

    // 2. Contents (multi-turn conversation history)
    QJsonArray contents;
    for (const auto& msg : state.messages) {
        QJsonObject turnObj;
        turnObj["role"] = (msg.role == "model" || msg.role == "assistant") ? "model" : "user";
        QJsonArray parts;

        // Text part
        if (!msg.content.empty()) {
            QJsonObject textPart;
            textPart["text"] = QString::fromStdString(msg.content);
            parts.append(textPart);
        }

        // Image parts
        for (const auto& imgData : msg.images) {
            QString mimeType = "image/png";
            QString b64;
            if (imgData.rfind("data:", 0) == 0) {
                // "data:image/png;base64,..."
                auto commaPos = imgData.find(',');
                if (commaPos != std::string::npos) {
                    auto semiPos = imgData.find(';');
                    if (semiPos != std::string::npos && semiPos > 5) {
                        mimeType = QString::fromStdString(imgData.substr(5, semiPos - 5));
                    }
                    b64 = QString::fromStdString(imgData.substr(commaPos + 1));
                }
            } else if (QFile::exists(QString::fromStdString(imgData))) {
                QFile file(QString::fromStdString(imgData));
                if (file.open(QIODevice::ReadOnly)) {
                    b64 = QString::fromLatin1(file.readAll().toBase64());
                    if (imgData.ends_with(".jpg") || imgData.ends_with(".jpeg")) mimeType = "image/jpeg";
                    else if (imgData.ends_with(".webp")) mimeType = "image/webp";
                }
            }

            if (!b64.isEmpty()) {
                QJsonObject inlineData;
                inlineData["mimeType"] = mimeType;
                inlineData["data"] = b64;
                QJsonObject imgPart;
                imgPart["inlineData"] = inlineData;
                parts.append(imgPart);
            }
        }

        if (!parts.isEmpty()) {
            turnObj["parts"] = parts;
            contents.append(turnObj);
        }
    }
    root["contents"] = contents;

    // 3. Tools (Google Search grounding)
    if (state.useSearch) {
        QJsonArray tools;
        QJsonObject searchTool;
        searchTool["googleSearch"] = QJsonObject{};
        tools.append(searchTool);
        root["tools"] = tools;
    }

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
    QJsonObject contentObj = firstCandidate["content"].toObject();
    QJsonArray partsArr = contentObj["parts"].toArray();

    QString modelText;
    for (const auto& pVal : partsArr) {
        QJsonObject pObj = pVal.toObject();
        if (pObj.contains("text")) {
            modelText += pObj["text"].toString();
        }
    }

    Core::Chat::ChatMessage assistantMsg;
    assistantMsg.role = "model";
    assistantMsg.content = modelText.toStdString();

    // Parse grounding metadata
    if (firstCandidate.contains("groundingMetadata")) {
        QJsonObject gMeta = firstCandidate["groundingMetadata"].toObject();
        QJsonArray chunks = gMeta["groundingChunks"].toArray();
        for (const auto& chVal : chunks) {
            QJsonObject web = chVal.toObject()["web"].toObject();
            QString uri = web["uri"].toString();
            QString title = web["title"].toString();
            if (!uri.isEmpty()) {
                assistantMsg.groundingSources.push_back(uri.toStdString());
            } else if (!title.isEmpty()) {
                assistantMsg.groundingSources.push_back(title.toStdString());
            }
        }
    }

    state.messages.push_back(assistantMsg);

    // Extract ```prompt ... ``` if present
    std::string promptBlock = Core::Chat::ChatNodeState::extractPromptBlock(assistantMsg.content);
    if (!promptBlock.empty()) {
        state.lastPrompt = promptBlock;
    }

    return true;
}

void GeminiChatService::sendChatTurn(
    Core::Chat::ChatNodeState state,
    std::function<void(bool success, const Core::Chat::ChatNodeState& updatedState, const QString& errorMsg)> callback
) {
    QString apiKey = GeminiClient::instance().getApiKey();
    if (apiKey.isEmpty()) {
        if (callback) callback(false, state, "Gemini API key is required. Set your API key in Settings.");
        return;
    }

    QString modelName = QString::fromStdString(state.getResolvedModelName());
    QUrl url(QString("https://generativelanguage.googleapis.com/v1beta/models/%1:generateContent?key=%2")
                 .arg(modelName, apiKey));

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject payload = buildChatPayload(state);
    QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    LogService::instance().logInfo("GeminiChat", QString("Sending chat turn with %1 message(s) to %2 (search=%3)")
                                                    .arg(state.messages.size())
                                                    .arg(modelName)
                                                    .arg(state.useSearch ? "true" : "false"));

    QNetworkReply* reply = m_nam.post(req, body);
    connect(reply, &QNetworkReply::finished, [this, reply, state, callback]() mutable {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            QJsonParseError parseErr;
            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseErr);
            if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
                QString err = "Failed to parse Gemini response: " + parseErr.errorString();
                LogService::instance().logError("GeminiChat", err);
                if (callback) callback(false, state, err);
                return;
            }

            QString parseError;
            if (parseChatResponse(doc.object(), state, &parseError)) {
                LogService::instance().logSuccess("GeminiChat", "Turn completed", QString::fromStdString(state.messages.back().content).left(80));
                if (callback) callback(true, state, QString());
            } else {
                LogService::instance().logError("GeminiChat", parseError);
                if (callback) callback(false, state, parseError);
            }
        } else {
            QString err = reply->errorString();
            QByteArray respBytes = reply->readAll();
            if (!respBytes.isEmpty()) {
                QJsonDocument errDoc = QJsonDocument::fromJson(respBytes);
                if (errDoc.isObject() && errDoc.object().contains("error")) {
                    err = errDoc.object()["error"].toObject()["message"].toString(err);
                }
            }
            LogService::instance().logError("GeminiChat", "Request failed: " + err);
            if (callback) callback(false, state, err);
        }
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
