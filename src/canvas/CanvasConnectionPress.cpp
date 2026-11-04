#include "ImageOutputLayout.h"
#include "CanvasWidgetSupport.h"

namespace UI {

bool CanvasWidget::beginConnectionOrResize(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    // Plain image entities resize from any edge or corner.
    Canvas::EntityId imageId = 0;
    if (const int handle = imageResizeHandleAt(worldPos, &imageId)) {
        auto image = m_scene.getEntity(imageId);
        m_isResizingNode = true;
        m_resizingNodeId = imageId;
        m_imageResizeHandle = handle;
        m_resizeStartWorldPos = worldPos;
        m_resizeInitialBounds = image->getBounds();
        m_scene.select(imageId, true);
        m_scene.bringToFront(imageId);
        setCursor(imageResizeCursor(handle));
        return true;
    }
    // Check bottom-right corner resize on all entities
    for (const auto &ent : m_scene.getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent.second);
        if (node && !node->isCollapsed() && !node->isHosted() && node->getKind() != Canvas::NodeKind::RerouteDot) {
            float rx = node->getBounds().x + node->getBounds().width;
            float ry = node->getBounds().y + node->getBounds().height;
            if (worldPos.x >= rx - 18.0f && worldPos.x <= rx + 6.0f && worldPos.y >= ry - 18.0f &&
                worldPos.y <= ry + 6.0f) {
                m_isResizingNode = true;
                m_resizingNodeId = node->getId();
                m_imageRenderer->getNodeUiRenderer().setInteractiveResize(
                    node->getId(), m_camera.getZoom() * float(devicePixelRatioF()));
                m_resizeStartWorldPos = worldPos;
                m_resizeInitialBounds = node->getBounds();
                m_scene.select(node->getId(), true);
                m_scene.bringToFront(node->getId());
                node->setResizeGripHovered(true);
                m_hoveredResizeNodeId = node->getId();
                setCursor(Qt::SizeFDiagCursor);
                return true;
            }
        }
    }

    // Check port connection wire dragging
    auto nearby = queryWithGhosts(Canvas::Rect{worldPos.x - 30.0f, worldPos.y - 30.0f, 60.0f, 60.0f});
    for (const auto &ent : nearby) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node && !node->isCollapsed()) {
            const auto *hitPort = node->hitTestPort(worldPos.x, worldPos.y, 18.0f);
            if (hitPort) {
                if (hitPort->direction == Canvas::PortDirection::Output) {
                    // Start dragging from output port
                    m_isConnecting = true;
                    m_connectingStartNodeId = node->getId();
                    m_connectingStartPortId = hitPort->id;
                    m_connectingStartWorldPos = node->getPortWorldPosition(hitPort->id);
                    m_connectingCurrentWorldPos = worldPos;
                    m_connectingColor = hitPort->getColor();
                    setCursor(Qt::CrossCursor);
                    return true;
                } else if (hitPort->direction == Canvas::PortDirection::Input) {
                    // Dragging on input port: disconnect attached wire if connected
                    std::shared_ptr<Canvas::ConnectionEntity> connToDisconnect = nullptr;
                    for (const auto &[cid, conn] : m_scene.getAllConnections()) {
                        if (conn->getToNodeId() == node->getId() && conn->getToPortId() == hitPort->id) {
                            connToDisconnect = conn;
                            break;
                        }
                    }

                    if (connToDisconnect) {
                        Canvas::EntityId fromNodeId = connToDisconnect->getFromNodeId();
                        std::string fromPortId = connToDisconnect->getFromPortId();
                        auto fromNode =
                            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(fromNodeId));

                        // Disconnect the wire and re-route dragging from its source output port
                        m_detachedConnection = connToDisconnect;
                        m_scene.removeConnection(connToDisconnect->getId());
                        Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
                        emit statusMessageChanged("Disconnected wire from " +
                                                  QString::fromStdString(hitPort->id));

                        if (fromNode) {
                            const auto *fromPort = fromNode->findPort(fromPortId);
                            m_isConnecting = true;
                            m_connectingStartNodeId = fromNodeId;
                            m_connectingStartPortId = fromPortId;
                            m_connectingStartWorldPos = fromNode->getPortWorldPosition(fromPortId);
                            m_connectingCurrentWorldPos = worldPos;
                            m_connectingColor = fromPort ? fromPort->getColor() : hitPort->getColor();
                            setCursor(Qt::CrossCursor);
                        }
                        return true;
                    } else {
                        // Input port has no connected wire - do not pull out new wire from input
                        return true;
                    }
                }
            }
        }
    }

    return false;
}

} // namespace UI
