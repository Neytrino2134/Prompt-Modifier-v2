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
                auto ent = m_scene.getEntity(session->nodeId);
                if (ent) {
                    QRectF cr = session->doc.cursorRect(session->cursorPosition);
                    float nodeWorldX = ent->getBounds().x + session->spec.innerRect().left() + cr.left()-session->scrollX;
                    float nodeWorldY =
                        ent->getBounds().y + session->spec.innerRect().top() + cr.top() - session->scrollY;
                    Canvas::Point2D screenPos =
                        m_camera.worldToScreen(nodeWorldX, nodeWorldY, width(), height());
                    float scaledW = std::max(2.0f, static_cast<float>(cr.width()) * m_camera.getZoom());
                    float scaledH = std::max(14.0f, static_cast<float>(cr.height()) * m_camera.getZoom());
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
