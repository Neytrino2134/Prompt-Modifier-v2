#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::handleGeminiChatMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                              float localY) {
    if (!node || node->isCollapsed())
        return;

    Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float hdrH = node->getHeaderHeight();
    float contentW = nw - 20.0f;

    float subHeaderY = hdrH + 6.0f;
    float subHeaderH = 30.0f;
    float modelW = 64.0f;
    float tabsW = contentW - modelW - 8.0f;
    QRectF tabsRect(10.0f, subHeaderY, tabsW, subHeaderH);
    QRectF modelRect(tabsRect.right() + 8.0f, subHeaderY, modelW, subHeaderH);

    float composerH = 92.0f;
    float composerY = nh - composerH - 12.0f;
    QRectF composerRect(10.0f, composerY, contentW, composerH);

    // 1. Clicks on persona tabs
    if (tabsRect.contains(localX, localY)) {
        const auto &personas = Core::Chat::ChatPersona::getAvailablePersonas();
        float tabItemW = tabsW / std::max(1.0f, static_cast<float>(personas.size()));
        int idx = static_cast<int>((localX - tabsRect.left()) / tabItemW);
        if (idx >= 0 && idx < static_cast<int>(personas.size())) {
            state.style = personas[idx].id;
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        return;
    }

    // 2. Clicks on model switch
    if (modelRect.contains(localX, localY)) {
        if (localX < modelRect.left() + modelRect.width() * 0.5f) {
            state.model = "flash";
        } else {
            state.model = "pro";
        }
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // 3. Clicks on composer area or its buttons
    if (composerRect.contains(localX, localY)) {
        float btnW = 28.0f;
        float btnColX = composerRect.right() - btnW - 6.0f;
        float btnYStart = composerRect.top() + 4.0f;
        float btnH = 18.0f;
        float btnGap = 3.0f;

        QRectF pasteBtn(btnColX, btnYStart, btnW, btnH);
        QRectF attachBtn(btnColX, btnYStart + (btnH + btnGap), btnW, btnH);
        QRectF searchBtn(btnColX, btnYStart + (btnH + btnGap) * 2.0f, btnW, btnH);
        QRectF sendBtn(btnColX, btnYStart + (btnH + btnGap) * 3.0f, btnW, btnH);

        if (pasteBtn.contains(localX, localY)) {
            const QClipboard *clipboard = QGuiApplication::clipboard();
            const QMimeData *mimeData = clipboard ? clipboard->mimeData() : nullptr;
            if (mimeData) {
                if (mimeData->hasImage()) {
                    QImage img = qvariant_cast<QImage>(mimeData->imageData());
                    if (!img.isNull()) {
                        QByteArray bytes;
                        QBuffer buf(&bytes);
                        buf.open(QIODevice::WriteOnly);
                        img.save(&buf, "PNG");
                        Core::Chat::ChatAttachment att;
                        att.name = "clipboard_image.png";
                        att.type = "image/png";
                        att.data =
                            "data:image/png;base64," + QString::fromLatin1(bytes.toBase64()).toStdString();
                        state.attachments.push_back(att);
                        state.saveToNode(*node);
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                        update();
                        return;
                    }
                } else if (mimeData->hasText()) {
                    state.currentInput += mimeData->text().toStdString();
                    state.saveToNode(*node);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                    return;
                }
            }
            return;
        }

        if (attachBtn.contains(localX, localY)) {
            QString path = QFileDialog::getOpenFileName(
                this, "Attach Image", Services::StoragePaths::directory(Services::StoragePaths::Category::Images), "Images (*.png *.jpg *.jpeg *.webp);;All Files (*.*)");
            if (!path.isEmpty()) {
                Core::Chat::ChatAttachment att;
                att.name = QFileInfo(path).fileName().toStdString();
                att.type = (path.endsWith(".jpg", Qt::CaseInsensitive) ||
                            path.endsWith(".jpeg", Qt::CaseInsensitive))
                               ? "image/jpeg"
                               : "image/png";
                att.data = path.toStdString();
                state.attachments.push_back(att);
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
            }
            return;
        }

        if (searchBtn.contains(localX, localY)) {
            state.useSearch = !state.useSearch;
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }

        if (sendBtn.contains(localX, localY)) {
            finishInNodeTextEdit();
            sendChatMessageForNode(node->getId());
            return;
        }

        // Inside text field area
        startInNodeTextEdit(node, "chat_input", QPointF(localX, localY));
        return;
    }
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
                newState.saveToNode(*n);
                emit statusMessageChanged("Gemini response received");
            } else {
                emit statusMessageChanged("Gemini chat error: " + errorMsg);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        });
}

} // namespace UI
