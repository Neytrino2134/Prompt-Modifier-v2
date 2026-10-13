#include "ImageOutputLayout.h"
#include "CanvasWidgetSupport.h"

namespace UI {

bool CanvasWidget::beginToolGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    // Dolly Zoom Tool: Click and drag horizontally to zoom
    if (m_currentTool == CanvasTool::DollyZoom || m_isZPressed) {
        m_isDollyZooming = true;
        m_dollyStartScreenPos = event->pos();
        m_dollyStartWorldPos = worldPos;
        m_dollyInitialZoom = m_camera.getZoom();
        setCursor(Qt::SizeHorCursor);
        return true;
    }

    // Cutter Tool: Click to delete wire or drag to slice
    if (m_currentTool == CanvasTool::Cutter) {
        auto hitConn = hitTestConnection(worldPos, 14.0f);
        if (hitConn) {
            m_commandHistory.executeCommand(
                std::make_unique<Commands::DeleteConnectionCommand>(&m_scene, hitConn));
            Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
            emit statusMessageChanged("Cut connection wire");
            m_hoveredConnectionId = 0;
            update();
            return true;
        }

        m_isCutting = true;
        m_cutStartWorldPos = worldPos;
        m_cutEndWorldPos = worldPos;
        m_cutScreenTrail.clear();
        m_cutScreenTrail.push_back(event->pos());
        return true;
    }

    // Reroute Tool: Click on canvas -> spawn Reroute Dot
    if (m_currentTool == CanvasTool::Reroute) {
        spawnNode(Canvas::NodeKind::RerouteDot, worldPos);
        return true;
    }

    // Selection Tool: Always box marquee select
    if (m_currentTool == CanvasTool::Selection) {
        if (!(event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
            m_scene.clearSelection();
        }
        m_isMarqueeSelecting = true;
        m_marqueeStartWorldPos = worldPos;
        m_currentMarqueeWorldRect = Canvas::Rect{worldPos.x, worldPos.y, 0.0f, 0.0f};
        return true;
    }

    return false;
}

} // namespace UI
