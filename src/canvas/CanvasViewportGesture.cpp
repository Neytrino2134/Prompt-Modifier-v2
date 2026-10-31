#include "TextInputLayout.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"

namespace UI {

bool CanvasWidget::updateViewportGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    const float w = float(width()), h = float(height());
    if (m_isDollyZooming) {
        float deltaX = static_cast<float>(event->pos().x() - m_dollyStartScreenPos.x());
        float factor = std::pow(1.008f, deltaX);
        float targetZoom = std::clamp(m_dollyInitialZoom * factor, 0.10f, 3.00f);

        float screenX = static_cast<float>(m_dollyStartScreenPos.x());
        float screenY = static_cast<float>(m_dollyStartScreenPos.y());
        float currentZoom = m_camera.getZoom();
        if (std::abs(currentZoom) > 0.0001f) {
            float stepFactor = targetZoom / currentZoom;
            m_camera.zoomAt(screenX, screenY, stepFactor, w, h);
            emit zoomChanged(m_camera.getZoom());
        }
        m_lastMousePos = event->pos();
        return true;
    }

    if (m_isPanning) {
        float deltaX = static_cast<float>(event->pos().x() - m_lastMousePos.x());
        float deltaY = static_cast<float>(event->pos().y() - m_lastMousePos.y());
        m_camera.pan(deltaX, deltaY);
        m_lastMousePos = event->pos();
        return true;
    }

    if (m_isCutting) {
        m_cutEndWorldPos = worldPos;
        m_cutScreenTrail.push_back(event->pos());
        update();
        m_lastMousePos = event->pos();
        return true;
    }

    // Cutter Tool Hover: Highlight connection under cursor in glowing Red
    if (m_currentTool == CanvasTool::Cutter) {
        auto hitConn = hitTestConnection(worldPos, 14.0f);
        Canvas::ConnectionId hitCid = hitConn ? hitConn->getId() : 0;

        if (m_hoveredConnectionId != hitCid) {
            for (const auto &[cid, conn] : m_scene.getAllConnections()) {
                conn->setHovered(cid == hitCid);
            }
            m_hoveredConnectionId = hitCid;
        }

        // A node header under the cutter marks the whole node: red border, click severs every link.
        Canvas::EntityId cutNodeId = 0;
        if (hitCid == 0) {
            if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(worldPos.x, worldPos.y));
                node && node->getKind() != Canvas::NodeKind::RerouteDot && !node->isHeaderHidden() &&
                worldPos.y - node->getBounds().y < node->getHeaderHeight())
                cutNodeId = node->getId();
        }
        const auto previousCutNode = static_cast<Canvas::EntityId>(property("cutNodeId").toULongLong());
        if (previousCutNode != cutNodeId) {
            if (auto old = m_scene.getEntity(previousCutNode)) old->setCutTarget(false);
            if (auto now = m_scene.getEntity(cutNodeId)) now->setCutTarget(true);
            setProperty("cutNodeId", QVariant::fromValue<qulonglong>(cutNodeId));
            // Every link of the marked node is lit red together with its border.
            if (hitCid == 0) {
                for (const auto &[cid, conn] : m_scene.getAllConnections()) conn->setHovered(false);
                if (cutNodeId != 0)
                    for (const auto &conn : m_scene.getConnectionsForNode(cutNodeId)) conn->setHovered(true);
            }
        }

        if (hitCid != 0) {
            StyledTooltip::showTooltip("Sever Connection", event->globalPosition().toPoint(),
                                       TooltipPlacement::AboveCursor, "Click to Cut");
        } else if (cutNodeId != 0) {
            StyledTooltip::showTooltip("Sever Node Connections", event->globalPosition().toPoint(),
                                       TooltipPlacement::AboveCursor, "Click to Cut all");
        } else {
            StyledTooltip::hideCanvasTooltip();
        }
        setCursor(Qt::CrossCursor); // The cutter cursor stays scissors over wires and headers.
        update();
        m_lastMousePos = event->pos();
        return true;
    }
    // Reroute Tool Hover: a wire under the pointer turns light grey and the cursor becomes a
    // dot-in-ring target (Rounded Gradient style), showing where a reroute will be inserted.
    if (m_currentTool == CanvasTool::Reroute) {
        Canvas::ConnectionId hitCid = 0;
        if (!m_scene.hitTest(worldPos.x, worldPos.y))
            if (auto hitConn = hitTestConnection(worldPos, 14.0f)) hitCid = hitConn->getId();
        if (m_hoveredConnectionId != hitCid) {
            for (const auto &[cid, conn] : m_scene.getAllConnections()) {
                conn->setHovered(cid == hitCid);
                if (cid == hitCid) conn->setHoverNeutral(true);
            }
            m_hoveredConnectionId = hitCid;
            update();
        }
        if (property("rerouteTargetActive").toBool() != (hitCid != 0))
            setProperty("rerouteTargetActive", hitCid != 0);
    } else if (m_currentTool != CanvasTool::Cutter && m_hoveredConnectionId != 0) {
        for (const auto &[cid, conn] : m_scene.getAllConnections()) {
            conn->setHovered(false);
        }
        m_hoveredConnectionId = 0;
    }
    if (m_currentTool != CanvasTool::Reroute && property("rerouteTargetActive").toBool())
        setProperty("rerouteTargetActive", false);
    if (m_currentTool != CanvasTool::Cutter && property("cutNodeId").toULongLong() != 0) {
        if (auto old = m_scene.getEntity(static_cast<Canvas::EntityId>(property("cutNodeId").toULongLong())))
            old->setCutTarget(false);
        for (const auto &[cid, conn] : m_scene.getAllConnections()) conn->setHovered(false);
        setProperty("cutNodeId", QVariant::fromValue<qulonglong>(0));
    }

    return false;
}

} // namespace UI
