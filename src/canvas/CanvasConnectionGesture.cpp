#include "TextInputLayout.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"

namespace UI {

bool CanvasWidget::updateConnectionGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    if (m_isConnecting) {
        m_connectingCurrentWorldPos = worldPos;
        m_hoveredNodeId = 0;
        m_hoveredPortId.clear();

        auto startEntity = m_scene.getEntity(m_connectingStartNodeId);
        auto startNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(startEntity);
        const auto *startPort = startNode ? startNode->findPort(m_connectingStartPortId) : nullptr;

        // Find candidate compatible input port under cursor to highlight and magnetic-snap
        auto nearby = m_scene.queryInRect(Canvas::Rect{worldPos.x - 40.0f, worldPos.y - 40.0f, 80.0f, 80.0f});
        for (const auto &ent : nearby) {
            if (ent && ent->getId() != m_connectingStartNodeId) {
                auto targetNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
                if (targetNode && !targetNode->isCollapsed()) {
                    const auto *targetPort = targetNode->hitTestPort(worldPos.x, worldPos.y, 22.0f);
                    if (targetPort && targetPort->direction == Canvas::PortDirection::Input) {
                        // Strict type compatibility check
                        if (startPort && m_scene.canConnect(startNode->getId(), startPort->id,
                                                            targetNode->getId(), targetPort->id)) {
                            m_hoveredNodeId = targetNode->getId();
                            m_hoveredPortId = targetPort->id;
                            // Magnetic snap wire to port center
                            m_connectingCurrentWorldPos = targetNode->getPortWorldPosition(targetPort->id);
                            setCursor(Qt::PointingHandCursor);
                            break;
                        }
                    }
                }
            }
        }

        if (m_hoveredNodeId == 0) {
            setCursor(Qt::CrossCursor);
        }

        m_lastMousePos = event->pos();
        return true;
    }

    return false;
}

} // namespace UI
