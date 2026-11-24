#include "TextInputLayout.h"
#include "TextFieldScroll.h"
#include "MediaViewerLayout.h"
#include "services/MediaPlayback.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"

namespace UI {

void CanvasWidget::mouseMoveEvent(QMouseEvent *event) {
    if (hostedMouseMove(event)) {
        update();
        return;
    }
    if (textFrameEditPointer(event, 1))
        return;
    if (property("rightDragPending").toBool() && (event->buttons() & Qt::RightButton)) {
        const QPoint delta = event->globalPosition().toPoint() - property("rightDragStart").toPoint();
        if (property("rightDragging").toBool() || delta.manhattanLength() >= QApplication::startDragDistance()) {
            if (!property("rightDragging").toBool()) { setProperty("rightDragging", true); setCursor(Qt::SizeAllCursor); }
            window()->move(property("rightDragWindowStart").toPoint() + delta);
        }
        return;
    }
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

    if (const auto smoothId = property("iconSmoothDragNode").toULongLong(); smoothId && (event->buttons() & Qt::LeftButton)) {
        if (const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(smoothId)))
            setIconSmoothStrengthFromX(node, worldPos.x - node->getBounds().x);
        setCursor(Qt::PointingHandCursor);
        event->accept();
        return;
    }
    const auto mediaSlider=property("mediaSliderNode").toULongLong();
    if(const auto id=property("textScrollNode").toULongLong();id&&(event->buttons()&Qt::LeftButton)) {
        auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(id));
        if(node)if(const auto field=Canvas::NodeLayout::findTextField(*node,property("textScrollField").toString().toStdString())) {
            const auto* session=m_textController.getSession();
            const float current=session?session->scrollY:0;
            const Canvas::TextFieldScroll scroll(*field,float(field->innerRect().height())+property("textScrollMaximum").toFloat(),current);
            const float target=scroll.position(worldPos.y-node->getBounds().y-property("textScrollGrab").toFloat());
            m_textController.scrollField(*node,*field,{0,current-target});
            m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();
        }
        setCursor(Qt::PointingHandCursor);event->accept();return;
    }
    if(mediaSlider&&(event->buttons()&Qt::LeftButton)){auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(mediaSlider));if(node){const Canvas::MediaViewerLayout l(*node);auto& player=Services::MediaPlayback::instance();const bool seek=property("mediaSliderControl").toInt()==20;const auto r=seek?l.seek():l.volume();const double fraction=std::clamp((worldPos.x-node->getBounds().x-r.left())/r.width(),0.,1.);if(seek)player.seek(qint64(fraction*player.duration()));else player.volume(int(fraction*100));}event->accept();return;}
    const auto editorScrollId=property("editorScrollNode").toULongLong();
    if(editorScrollId&&(event->buttons()&Qt::LeftButton)) {
        const auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(editorScrollId));
        if(node)Canvas::EditorCanvasPaging::scrollTo(*node,property("editorScrollOutput").toBool(),worldPos.y-node->getBounds().y-property("editorScrollOffset").toDouble());
        setCursor(Qt::PointingHandCursor);update();event->accept();return;
    }
    setProperty("editorScrollNode",QVariant());
    const auto panelDragId=property("inputPanelDragNode").toULongLong();
    if(panelDragId&&(event->buttons()&Qt::LeftButton)) {
        const auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(panelDragId));
        if(node&&node->getKind()==Canvas::NodeKind::ImageInput) {
            node->setProperty("fs_panel_x",std::to_string(property("inputPanelDragOriginX").toDouble()+worldPos.x-property("inputPanelDragStartX").toDouble()));
            node->setProperty("fs_panel_y",std::to_string(property("inputPanelDragOriginY").toDouble()+worldPos.y-property("inputPanelDragStartY").toDouble()));
            node->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            setCursor(Qt::SizeAllCursor);update();event->accept();return;
        }
    }
    setProperty("inputPanelDragNode",QVariant());
    const auto editorLowerId=property("editorLowerResizeNode").toULongLong();
    if(editorLowerId&&(event->buttons()&Qt::LeftButton)) {
        const auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(editorLowerId));
        if(node&&node->getKind()==Canvas::NodeKind::ImageEditor) {
            const Canvas::ImageEditorLayout layout(*node);
            const double extra=std::clamp(property("editorLowerResizeStartExtra").toDouble()-(worldPos.y-property("editorLowerResizeStartY").toDouble()),
                                          double(layout.minLowerExtra),double(layout.maxLowerExtra));
            node->setProperty("editor_lower_extra",std::to_string(extra));
            node->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            setCursor(Qt::SizeVerCursor);update();event->accept();return;
        }
    }
    setProperty("editorLowerResizeNode",QVariant());
    const auto lowerResizeId = property("inputLowerResizeNode").toULongLong();
    if (lowerResizeId && (event->buttons() & Qt::LeftButton)) {
        const auto node =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(lowerResizeId));
        if (node && node->getKind() == Canvas::NodeKind::ImageInput) {
            const Canvas::ImageInputLayout layout(*node);
            const auto startY = property("inputLowerResizeStartY").toDouble();
            const auto startHeight = property("inputLowerResizeStartHeight").toDouble();
            const auto height = std::clamp(
                startHeight - (worldPos.y - startY),
                double(layout.minLowerSectionHeight), double(layout.maxLowerSectionHeight));
            node->setProperty("input_lower_height", std::to_string(height));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            setCursor(Qt::SizeVerCursor);
            update();
            event->accept();
            return;
        }
    }
    setProperty("inputLowerResizeNode", QVariant());

    const auto scrollNodeId = property("inputScrollNode").toULongLong();
    if (scrollNodeId && (event->buttons() & Qt::LeftButton)) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(scrollNodeId));
        if (node && node->getKind() == Canvas::NodeKind::ImageInput) {
            const Canvas::ImageInputLayout layout(*node);
            const bool result = property("inputScrollResult").toBool();
            const auto track = layout.scrollTrack(result), thumb = layout.scrollThumb(result);
            const double travel = track.height() - thumb.height();
            const double fraction = travel > 0
                                        ? std::clamp((worldPos.y - node->getBounds().y -
                                                      property("inputScrollGrab").toDouble() - track.y()) /
                                                         travel,
                                                     0., 1.)
                                        : 0.;
            const int offset =
                qRound(fraction * layout.maxOffset(result) / layout.columns(result)) * layout.columns(result);
            node->setProperty(result ? "input_result_page" : "input_page", std::to_string(offset));
            node->markDirty();
            update();
            event->accept();
            return;
        }
    }
    setProperty("inputScrollNode", QVariant());
    if (event->buttons() == Qt::NoButton && (arrowBarPointerHover(event) || rectangleBarPointerHover(event))) {
        requestFrame();
        return;
    }
    if (event->buttons() == Qt::NoButton && m_currentTool == CanvasTool::Edit) {
        bool tip = false;
        if (arrowEndAt(worldPos, tip)) {
            setCursor(Qt::OpenHandCursor);
            m_lastMousePos = event->pos();
            return;
        }
        if (!m_scene.hitTest(worldPos.x, worldPos.y) &&
            m_scene.hitTestArrow(worldPos.x, worldPos.y, 8.f / std::clamp(m_camera.getZoom(), .05f, 4.f))) {
            setCursor(Qt::SizeAllCursor);
            m_lastMousePos = event->pos();
            return;
        }
    }
    if (updateArrowGesture(event, worldPos))
        return;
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
    if (event->buttons() == Qt::NoButton && imageBarPointerHover(event, worldPos)) {
        requestFrame();
        return;
    }
    if (event->buttons() == Qt::NoButton && groupPointerHover(event, worldPos)) {
        requestFrame();
        return;
    }
    updatePointerHover(event, worldPos);
    update();
}

} // namespace UI
