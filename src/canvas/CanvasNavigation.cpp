#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::setActiveTool(CanvasTool tool) {
    if (m_currentTool == tool)
        return;

    if (m_currentTool == CanvasTool::Cutter && tool != CanvasTool::Cutter) {
        if (m_hoveredConnectionId != 0) {
            for (const auto &[cid, conn] : m_scene.getAllConnections()) {
                conn->setHovered(false);
            }
            m_hoveredConnectionId = 0;
        }
    }

    m_currentTool = tool;

    if (tool == CanvasTool::Cutter) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Selection) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Reroute) {
        setCursor(Qt::PointingHandCursor);
    } else if (tool == CanvasTool::DollyZoom) {
        setCursor(Qt::SizeHorCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }

    emit toolChanged(tool);
}

void CanvasWidget::wheelEvent(QWheelEvent *event) {
    StyledTooltip::hideTooltip();
    float delta = event->angleDelta().y();
    if (std::abs(delta) < 1.0f)
        return;

    // Smooth exponential zoom factor
    float zoomFactor = (delta > 0) ? 1.15f : (1.0f / 1.15f);

    float screenX = static_cast<float>(event->position().x());
    float screenY = static_cast<float>(event->position().y());
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());

    if (m_textController.isActive()) {
        Canvas::Point2D worldPos = m_camera.screenToWorld(screenX, screenY, w, h);
        auto ent = m_scene.getEntity(m_textController.getActiveNodeId());
        if (ent) {
            float localX = worldPos.x - ent->getBounds().x;
            float localY = worldPos.y - ent->getBounds().y;
            if (m_textController.handleWheel(m_textController.getActiveNodeId(), QPointF(localX, localY),
                                             delta)) {
                return;
            }
        }
    }

    Canvas::Point2D hoverWorldPos = m_camera.screenToWorld(screenX, screenY, w, h);
    auto hitEntity = m_scene.hitTest(hoverWorldPos.x, hoverWorldPos.y);
    auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
    if (hitNode && hitNode->getKind() == Canvas::NodeKind::BatchPrepare && !hitNode->isCollapsed()) {
        const auto state = Core::Batch::BatchPrepareNodeState::fromNode(*hitNode);
        const float x = hoverWorldPos.x - hitNode->getBounds().x;
        const int column = int(x / (hitNode->getBounds().width / 4));
        const auto key = column == 3   ? "batch_pack_scroll"
                         : column == 1 ? "batch_slice_scroll"
                                       : "batch_input_scroll";
        const int limit = std::max(0, column == 3   ? int(state.packs.size()) - 6
                                      : column == 1 ? int(state.slicedImages.size()) - 4
                                                    : int(state.inputImages.size()) - 4);
        int value = QString::fromStdString(hitNode->getProperty(key, "0")).toInt();
        value = std::clamp(value + (delta < 0 ? 1 : -1), 0, limit);
        hitNode->setProperty(key, std::to_string(value));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
        return;
    }
    if (hitNode && hitNode->getKind() == Canvas::NodeKind::GeminiChat && !hitNode->isCollapsed()) {
        float localX = hoverWorldPos.x - hitNode->getBounds().x;
        float localY = hoverWorldPos.y - hitNode->getBounds().y;
        float hdrH = hitNode->getHeaderHeight();
        float subHeaderY = hdrH + 6.0f;
        float subHeaderH = 30.0f;
        float composerH = 92.0f;
        float composerY = hitNode->getBounds().height - composerH - 12.0f;
        float msgListY = subHeaderY + subHeaderH + 6.0f;
        float msgListH = composerY - msgListY - 6.0f;
        QRectF msgListRect(10.0f, msgListY, hitNode->getBounds().width - 20.0f, msgListH);
        if (msgListRect.contains(localX, localY)) {
            auto state = Core::Chat::ChatNodeState::fromNode(*hitNode);
            state.scrollOffsetY = std::max(0.0f, state.scrollOffsetY - delta * 0.5f);
            state.saveToNode(*hitNode);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return;
        }
    }

    if (hitNode &&
        (hitNode->getKind() == Canvas::NodeKind::ThreeDViewer ||
         hitNode->getKind() == Canvas::NodeKind::ThreeDGenerator) &&
        !hitNode->isCollapsed()) {
        float localX = hoverWorldPos.x - hitNode->getBounds().x;
        float localY = hoverWorldPos.y - hitNode->getBounds().y;
        float nw = hitNode->getBounds().width;
        float nh = hitNode->getBounds().height;
        float vpY = hitNode->getHeaderHeight() + 32.0f;
        float vpH = nh - vpY - 40.0f;
        QRectF vpRect(10, vpY, nw - 20.0f, vpH);
        if (vpRect.contains(localX, localY)) {
            float dist =
                static_cast<float>(std::atof(hitNode->getProperty("threed_distance", "2.5").c_str()));
            float step = delta > 0 ? -0.2f : 0.2f;
            dist = std::clamp(dist + step, 0.6f, 10.0f);
            hitNode->setProperty("threed_distance", std::to_string(dist));
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return;
        }
    }

    m_camera.zoomAt(screenX, screenY, zoomFactor, w, h);
    emit zoomChanged(m_camera.getZoom());
}

} // namespace UI
