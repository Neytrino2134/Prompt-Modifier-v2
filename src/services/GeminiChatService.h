#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <functional>
#include <memory>
#include "core/chat/ChatNodeState.h"

namespace Canvas {
class CanvasScene;
class NodeEntity;
using EntityId = uint64_t;
}

namespace Services {

class GeminiChatService : public QObject {
    Q_OBJECT

public:
    static GeminiChatService& instance();

    // AI Chat transport for both providers. The conversation is stored provider-neutral (roles user / model,
    // images as paths or data URLs) and converted for the provider of the model chosen for the next turn.
    QJsonObject buildChatPayload(const Core::Chat::ChatNodeState& state) const;                       // Google generateContent
    QJsonObject buildOpenAiPayload(const Core::Chat::ChatNodeState& state, const QString& model) const; // OpenAI Responses API
    bool parseChatResponse(const QJsonObject& responseObj, Core::Chat::ChatNodeState& state, QString* errorMsg = nullptr) const;
    bool parseOpenAiResponse(const QJsonObject& responseObj, Core::Chat::ChatNodeState& state, const QString& model, QString* errorMsg = nullptr) const;

    void sendChatTurn(
        Core::Chat::ChatNodeState state,
        std::function<void(bool success, const Core::Chat::ChatNodeState& updatedState, const QString& errorMsg)> callback
    );

    void executeNodeChat(
        Canvas::CanvasScene& scene,
        Canvas::EntityId nodeId,
        std::function<void(bool success, const QString& errorMsg)> callback = nullptr
    );

signals:
    void chatTurnStarted(Canvas::EntityId nodeId);
    void chatTurnFinished(Canvas::EntityId nodeId, bool success, const QString& message);

private:
    explicit GeminiChatService(QObject* parent = nullptr);
    ~GeminiChatService() override = default;

    QNetworkAccessManager m_nam;
};

} // namespace Services
