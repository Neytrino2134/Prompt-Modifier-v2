#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::handleGeminiChatMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                              float localY) {
    if (!node || node->isCollapsed())
        return;

    Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(*node);
    const Canvas::ChatLayout layout(*node);
    const auto &personas = Core::Chat::ChatPersona::getAvailablePersonas();
    const QPointF point(localX, localY);
    const int control = layout.hit(point, int(personas.size()), !state.messages.empty());
    const auto refresh = [&] {
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    };

    if (control == Canvas::ChatLayout::ModesToggle) { // open / close the icon panel
        const bool open = layout.modesCollapsed;
        node->setProperty("chat_modes_collapsed", open ? "0" : "1");
        Rendering::ToggleAnimationManager::instance().animate(node->getId(), 9300, open, [canvas = QPointer<CanvasWidget>(this), id = node->getId()] {
            if (canvas) {
                canvas->m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
                canvas->update();
            }
        });
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }
    if (control >= Canvas::ChatLayout::PersonaBase) { // persona tabs (text row or icon panel)
        const int index = control - Canvas::ChatLayout::PersonaBase;
        if (index < int(personas.size()))
            chooseChatMode(node, index, -1);
        return;
    }
    if (control == Canvas::ChatLayout::Flash || control == Canvas::ChatLayout::Pro) { // model switch
        chooseChatMode(node, -1, control == Canvas::ChatLayout::Pro ? 1 : 0);
        return;
    }
    if (control == Canvas::ChatLayout::Clear) {
        if (node->isGenerating())
            return;
        state.messages.clear();
        state.lastPrompt.clear();
        state.scrollOffsetY = 0.0f;
        refresh();
        return;
    }
    if (control == Canvas::ChatLayout::Paste) {
        const QClipboard *clipboard = QGuiApplication::clipboard();
        const QMimeData *mimeData = clipboard ? clipboard->mimeData() : nullptr;
        if (mimeData && mimeData->hasImage()) {
            QImage img = qvariant_cast<QImage>(mimeData->imageData());
            if (!img.isNull()) {
                QByteArray bytes;
                QBuffer buf(&bytes);
                buf.open(QIODevice::WriteOnly);
                img.save(&buf, "PNG");
                Core::Chat::ChatAttachment att;
                att.name = "clipboard_image.png";
                att.type = "image/png";
                att.data = "data:image/png;base64," + QString::fromLatin1(bytes.toBase64()).toStdString();
                state.attachments.push_back(att);
                refresh();
            }
        } else if (mimeData && mimeData->hasText()) {
            state.currentInput += mimeData->text().toStdString();
            refresh();
        }
        return;
    }
    if (control == Canvas::ChatLayout::Attach) {
        QString path = QFileDialog::getOpenFileName(
            this, "Attach Image", Services::StoragePaths::directory(Services::StoragePaths::Category::Images), "Images (*.png *.jpg *.jpeg *.webp);;All Files (*.*)");
        if (!path.isEmpty()) {
            Core::Chat::ChatAttachment att;
            att.name = QFileInfo(path).fileName().toStdString();
            att.type = (path.endsWith(".jpg", Qt::CaseInsensitive) || path.endsWith(".jpeg", Qt::CaseInsensitive)) ? "image/jpeg" : "image/png";
            att.data = path.toStdString();
            state.attachments.push_back(att);
            refresh();
        }
        return;
    }
    if (control == Canvas::ChatLayout::Search) {
        state.useSearch = !state.useSearch;
        refresh();
        return;
    }
    if (control == Canvas::ChatLayout::Send) {
        finishInNodeTextEdit();
        sendChatMessageForNode(node->getId());
        return;
    }
    // Inside the text field area
    if (layout.composer().contains(point))
        startInNodeTextEdit(node, "chat_input", point);
}
void CanvasWidget::chooseChatMode(const std::shared_ptr<Canvas::NodeEntity> &node, int persona, int model) {
    if (!node)
        return;
    auto state = Core::Chat::ChatNodeState::fromNode(*node);
    const auto &personas = Core::Chat::ChatPersona::getAvailablePersonas();
    const auto animate = [&](int baseAnim) {
        // every move runs on its own animation id, so a quick second click restarts from the current position
        const auto parity = baseAnim == Canvas::ChatLayout::kPersonaAnim ? "chat_persona_par" : "chat_model_par";
        const bool next = node->getProperty(parity, "0") != "1";
        node->setProperty(parity, next ? "1" : "0");
        Rendering::ToggleAnimationManager::instance().animate(node->getId(), baseAnim + (next ? 1 : 0), true,
            [canvas = QPointer<CanvasWidget>(this), id = node->getId()] {
                if (canvas) {
                    canvas->m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
                    canvas->update();
                }
            });
    };
    if (persona >= 0 && persona < int(personas.size()) && state.style != personas[persona].id) {
        int old = 0;
        for (int i = 0; i < int(personas.size()); ++i)
            if (state.style == personas[i].id)
                old = i;
        const float from = Canvas::ChatLayout::slide(*node, "chat_persona_from", "chat_persona_par", Canvas::ChatLayout::kPersonaAnim, float(old));
        node->setProperty("chat_persona_from", std::to_string(from));
        state.style = personas[persona].id;
        animate(Canvas::ChatLayout::kPersonaAnim);
    }
    if (model >= 0) {
        const bool wasPro = state.model == "pro" || state.model.find("pro") != std::string::npos;
        if (wasPro != (model == 1)) {
            const float from = Canvas::ChatLayout::slide(*node, "chat_model_from", "chat_model_par", Canvas::ChatLayout::kModelAnim, wasPro ? 1.f : 0.f);
            node->setProperty("chat_model_from", std::to_string(from));
            state.model = model == 1 ? "pro" : "flash";
            animate(Canvas::ChatLayout::kModelAnim);
        }
    }
    state.saveToNode(*node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}
void CanvasWidget::sendChatMessageForNode(Canvas::EntityId nodeId) {
    auto ent = m_scene.getEntity(nodeId);
    auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
    if (!node || node->isGenerating())
        return;

    Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(*node);
    if (state.currentInput.empty()) {
        for (const auto &[connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == nodeId && conn->getToPortId() == "in_query") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    state.currentInput = srcNode->getContentText();
                    break;
                }
            }
        }
    }

    if (state.currentInput.empty() && state.attachments.empty()) {
        emit statusMessageChanged("Cannot send empty chat message.");
        return;
    }

    Core::Chat::ChatMessage userMsg;
    userMsg.role = "user";
    userMsg.content = state.currentInput;
    for (const auto &att : state.attachments) {
        if (!att.data.empty())
            userMsg.images.push_back(att.data);
    }
    state.messages.push_back(userMsg);
    state.currentInput.clear();
    state.attachments.clear();
    state.scrollOffsetY = 1.0e6f; // the list clamps this: stay at the newest message

    node->setGenerating(true);
    state.saveToNode(*node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
    update();

    Services::GeminiChatService::instance().sendChatTurn(
        state, [this, nodeId, token = m_scene.lifetime()](
                   bool success, const Core::Chat::ChatNodeState &newState, const QString &errorMsg) {
            if (token.expired())
                return;
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n)
                return;

            n->setGenerating(false);
            if (success) {
                auto saved = newState;
                saved.scrollOffsetY = 1.0e6f;
                saved.saveToNode(*n);
                emit statusMessageChanged("AI response received");
            } else {
                emit statusMessageChanged("AI chat error: " + errorMsg);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        });
}

} // namespace UI

