#include "ImageOutputLayout.h"
#include "CanvasWidgetSupport.h"
#include "ImageEditorLayout.h"
#include "NodePresentation.h"

namespace UI {

void CanvasWidget::mousePressEvent(QMouseEvent *event) {
    if (hostedMousePress(event))
        return;
    // A fresh press owns the gesture, even if a popup/native drag swallowed
    // the preceding release. Stale gallery gestures must not capture headers.
    if(event->button()==Qt::LeftButton) {
        finishNodeGeometryGesture();
        for(const char *key:{"textScrollNode","editorScrollNode","inputScrollNode","mediaSliderNode","inputLowerResizeNode","editorInputPreviewPath"})
            setProperty(key,QVariant());
        m_dragImageCandidateNodeId=0;
        m_clickCandidateImageBox=false;
        m_clickCandidateNodeId=0;
        resetGroupGesture();
    }
    if (selectionPanelPress(event))
        return;
    if (arrowBarPress(event) || rectangleBarPress(event) || imageBarPress(event)) {
        // A double-click that follows lands on the bar again, not on the image or text frame below.
        setProperty("barClickMs", QVariant::fromValue(QDateTime::currentMSecsSinceEpoch()));
        // Font controls of a text frame being edited: typing continues in the frame.
        if (auto *editor = findChild<QPlainTextEdit *>("TextFrameEditor", Qt::FindDirectChildrenOnly))
            editor->setFocus(Qt::OtherFocusReason);
        return;
    }
    // In-place text frame editing: clicks inside the frame move the caret / select.
    if (textFrameEditPointer(event, 0))
        return;
    update();
    StyledTooltip::hideTooltip();
    if (m_glassTestVisible && event->button() == Qt::LeftButton &&
        glassTestRect().contains(float(event->pos().x()), float(event->pos().y()))) {
        const auto r = glassTestRect();
        m_glassTestPosition = QPoint(qRound(r.x), qRound(r.y));
        m_glassDragOffset = event->pos() - m_glassTestPosition;
        m_glassTestDragging = true;
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    m_lastMousePos = event->pos();
    m_activeGroupId = 0;
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()),
                                                      static_cast<float>(event->pos().y()), w, h);

    // If in-node text editing is active and user clicked outside the active field, finish editing
    if(event->button()==Qt::LeftButton && m_textDoubleClickClock.isValid()) {
        const bool nearby=m_textDoubleClickClock.elapsed()<=QApplication::doubleClickInterval() &&
            (event->pos()-m_textDoubleClickPosition).manhattanLength()<=QApplication::startDragDistance();
        m_textDoubleClickClock.invalidate();
        if(nearby) {
            auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(worldPos.x,worldPos.y));
            if(node&&node->getId()==m_textDoubleClickNode) {
                const QPointF local(worldPos.x-node->getBounds().x,worldPos.y-node->getBounds().y);
                const auto field=Canvas::NodeLayout::hitTestTextField(*node,local);
                if(field&&field->fieldKey==m_textDoubleClickField&&m_textController.isFieldActive(node->getId(),field->fieldKey)) {
                    m_textController.handleMouseTripleClick(local);update();event->accept();return;
                }
            }
        }
    }
    if (m_textController.isActive()) {
        bool clickOnActiveField = false;
        auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
        if (hitEntity && hitEntity->getId() == m_textController.getActiveNodeId()) {
            auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
            if (hitNode) {
                float lx = worldPos.x - hitNode->getBounds().x;
                float ly = worldPos.y - hitNode->getBounds().y;
                auto field = Canvas::NodeLayout::hitTestTextField(*hitNode, QPointF(lx, ly));
                if (field && field->fieldKey == m_textController.getActiveFieldKey()) {
                    clickOnActiveField = true;
                }
            }
        }
        if (!clickOnActiveField) {
            finishInNodeTextEdit();
        }
    }

    // 1. Right Click -> Context Menu (Add Node Palette)
    if (event->button() == Qt::RightButton) {
        auto batch = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(worldPos.x, worldPos.y));
        if (batch && batch->getKind() == Canvas::NodeKind::BatchPrepare) {
            showBatchPrepareMenu(batch, event->globalPosition().toPoint());
            return;
        }
        // Any tool other than Edit: a right click on empty canvas drops it and returns to the Edit tool.
        if (m_currentTool != CanvasTool::Edit && m_currentTool != CanvasTool::DollyZoom &&
            !m_scene.hitTest(worldPos.x, worldPos.y)) {
            selectTool(CanvasTool::Edit);
            update();
            event->accept();
            return;
        }
        // Empty canvas: a right click opens the menu on release, a right drag moves the window.
        if (!m_scene.hitTest(worldPos.x, worldPos.y) && !window()->isMaximized() && !window()->isFullScreen()) {
            setProperty("rightDragPending", true);
            setProperty("rightDragStart", event->globalPosition().toPoint());
            setProperty("rightDragWindowStart", window()->pos());
            setProperty("rightDragPos", event->pos());
            setProperty("rightDragWorld", QPointF(worldPos.x, worldPos.y));
            return;
        }
        showContextMenu(event->pos(), worldPos);
        return;
    }

    // Shift+click inside an AI Image Editor image window extends the frame range instead of switching tools.
    if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ShiftModifier) &&
        !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        auto editor = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(worldPos.x, worldPos.y));
        if (editor && editor->getKind() == Canvas::NodeKind::ImageEditor && !editor->isCollapsed() && !Canvas::NodePresentation::simple()) {
            const Canvas::ImageEditorLayout layout(*editor);
            const QPointF local(worldPos.x - editor->getBounds().x, worldPos.y - editor->getBounds().y);
            if (layout.inputViewport().contains(local) || layout.outputViewport().contains(local) ||
                (layout.historyCapacity() > 0 && layout.historyViewport().contains(local))) {
                if (!editor->isSelected()) m_scene.select(editor->getId(), true);
                if (handleNodePointerPress(editor, event, worldPos)) return;
            }
        }
    }
    // Ctrl+Alt on a grouped node's header, or Alt on a grouped nodeless image / text frame, pulls it
    // out of its group (before Alt panning).
    if (groupDetachPress(event, worldPos))
        return;

    // 2. Space / Alt or Middle Mouse Button -> Pan
    const bool rerouteModifierClick =
        m_currentTool == CanvasTool::Reroute &&
        (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) ==
            (Qt::ControlModifier | Qt::AltModifier);
    if (event->button() == Qt::MiddleButton || m_isSpacePanning ||
        (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier) &&
         !rerouteModifierClick)) {
        m_isPanning = true;
        setCursor(Qt::ClosedHandCursor);
        return;
    }

    // 3. Left Mouse Button -> Tool Actions & Entity Interactions
    if (event->button() == Qt::LeftButton) {
        // Group header buttons win over tools (Shift switches to the Selection tool).
        if (groupButtonPress(event, worldPos))
            return;
        if (beginToolGesture(event, worldPos))
            return;
        if (beginConnectionOrResize(event, worldPos))
            return;
        auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
        if (hitEntity) {
            bool isCtrl = (event->modifiers() & Qt::ControlModifier);
            bool isShift = (event->modifiers() & Qt::ShiftModifier);

            if (isCtrl) {
                m_scene.toggleSelect(hitEntity->getId());
            } else if (isShift) {
                if (hitEntity->getType() == Canvas::EntityType::Image)
                    m_scene.toggleSelect(hitEntity->getId());
                else
                    m_scene.select(hitEntity->getId(), false);
            } else {
                if (!hitEntity->isSelected()) {
                    m_scene.select(hitEntity->getId(), true);
                }
                m_scene.bringToFront(hitEntity->getId());
            }

            auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
            if (hitNode && !isCtrl && !isShift && handleNodePointerPress(hitNode, event, worldPos))
                return;
            else if (!hitNode) {
                // If clicked an image entity, allow dragging
                m_isDraggingEntities = true;
                m_dragStartWorldPos = worldPos;
                m_draggingInitialPositions.clear();
                auto selected = m_scene.getSelectedEntities();
                for (const auto &sEnt : selected) {
                    m_draggingInitialPositions.push_back(
                        {sEnt->getId(), Canvas::Point2D{sEnt->getBounds().x, sEnt->getBounds().y}});
                }
            }
        } else {
            if (groupHeaderPress(event, worldPos))
                return;
            // A mind-map arrow under the pointer is selected instead of panning.
            if (selectArrowAt(event, worldPos))
                return;
            // Clicked empty canvas
            if (!(event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
                m_scene.clearSelection();
            }

            // In Edit Tool: Left drag on empty canvas pans the view like Hand tool!
            if (m_currentTool == CanvasTool::Edit) {
                m_isPanning = true;
                setCursor(Qt::ClosedHandCursor);
                return;
            }

            // Start marquee selection
            m_isMarqueeSelecting = true;
            m_marqueeStartWorldPos = worldPos;
            m_currentMarqueeWorldRect = Canvas::Rect{worldPos.x, worldPos.y, 0.0f, 0.0f};
        }
    }
}

} // namespace UI


