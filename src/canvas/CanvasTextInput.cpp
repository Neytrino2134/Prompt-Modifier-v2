#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::startInNodeTextEdit(const std::shared_ptr<Canvas::NodeEntity> &node,
                                       const std::string &fieldKey, const QPointF &clickPosInNode) {
    if (!node || node->isCollapsed())
        return;
    m_textController.startEditing(m_scene, node->getId(), fieldKey, clickPosInNode);
    setProperty("shortcutTextEditing", m_textController.isActive());
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::finishInNodeTextEdit() {
    if (m_textController.isActive()) {
        auto nid = m_textController.getActiveNodeId();
        m_textController.finishEditing(m_scene);
        setProperty("shortcutTextEditing", false);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(nid);
        update();
    }
}

void CanvasWidget::startInlineTextEdit(const std::shared_ptr<Canvas::NodeEntity> &node) {
    startInNodeTextEdit(node, "content");
}

void CanvasWidget::finishInlineTextEdit() { finishInNodeTextEdit(); }

void CanvasWidget::inputMethodEvent(QInputMethodEvent *event) {
    if (hostedInputMethod(event))
        return;
    if (m_textController.handleInputMethod(m_scene, event)) {
        event->accept();
        return;
    }
    QWidget::inputMethodEvent(event);
}

QVariant CanvasWidget::inputMethodQuery(Qt::InputMethodQuery query) const {
    if (m_textController.isActive()) {
        const auto *session = m_textController.getSession();
        if (session) {
            if (query == Qt::ImCursorRectangle) {
                auto ent = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(session->nodeId));
                if (ent) {
                    const auto camera = cameraForNode(*ent); // a docked or detached node has its own
                    QRectF cr = session->doc.cursorRect(session->cursorPosition);
                    float nodeWorldX = ent->getBounds().x + session->spec.innerRect().left() + cr.left()-session->scrollX;
                    float nodeWorldY =
                        ent->getBounds().y + session->spec.innerRect().top() + cr.top() - session->scrollY;
                    Canvas::Point2D screenPos =
                        camera.worldToScreen(nodeWorldX, nodeWorldY, width(), height());
                    float scaledW = std::max(2.0f, static_cast<float>(cr.width()) * camera.getZoom());
                    float scaledH = std::max(14.0f, static_cast<float>(cr.height()) * camera.getZoom());
                    return QRectF(screenPos.x, screenPos.y, scaledW, scaledH);
                }
            } else if (query == Qt::ImSurroundingText) {
                return session->doc.toPlainText();
            } else if (query == Qt::ImCursorPosition) {
                return session->cursorPosition;
            } else if (query == Qt::ImAnchorPosition) {
                return session->anchorPosition;
            }
        }
    }
    return QWidget::inputMethodQuery(query);
}

} // namespace UI
