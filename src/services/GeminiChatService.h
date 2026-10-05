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

    QJsonObject buildChatPayload(const Core::Chat::ChatNodeState& state) const;
    bool parseChatResponse(const QJsonObject& responseObj, Core::Chat::ChatNodeState& state, QString* errorMsg = nullptr) const;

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
