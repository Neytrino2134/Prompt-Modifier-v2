#include "TextInputLayout.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"

namespace UI {

void CanvasWidget::mouseMoveEvent(QMouseEvent *event) {
    if (m_glassTestDragging) {
        const auto r = glassTestRect();
        const QPoint p = event->pos() - m_glassDragOffset;
        m_glassTestPosition = QPoint(std::clamp(p.x(), 0, std::max(0, width() - qRound(r.width))),
                                     std::clamp(p.y(), 0, std::max(0, height() - qRound(r.height))));
        update();
        event->accept();
        return;
    }
    if (m_glassTestVisible && event->buttons() == Qt::NoButton &&
        glassTestRect().contains(float(event->pos().x()), float(event->pos().y()))) {
        StyledTooltip::hideTooltip();
        setCursor(Qt::OpenHandCursor);
        event->accept();
        return;
    }
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()),
                                                      static_cast<float>(event->pos().y()), w, h);

    if (updateMediaDragGesture(event, worldPos)) {
        update();
        return;
    }
    if (updateViewportGesture(event, worldPos)) {
        update();
        return;
    }
    if (updateConnectionGesture(event, worldPos)) {
        update();
        return;
    }
    if (updateNodeResizeCropGesture(event, worldPos)) {
        update();
        return;
    }
    if (updateNodeMoveGesture(event, worldPos)) {
        update();
        return;
    }
    updatePointerHover(event, worldPos);
    update();
}

} // namespace UI
