#include "CanvasWidgetSupport.h"
#include "NodeHostWindow.h"
#include "app/Localization.h"
#include "services/ImageDrop.h"
#include <QGuiApplication>
#include <QWindow>

namespace UI {
using Canvas::DockSlot;

// Runs canvas input against a hosted node: the camera maps canvas pixels at `origin` to the
// node's corner at 100%, so the ordinary press/move/text handlers work on it unchanged.
struct CanvasWidget::HostScope {
    CanvasWidget &canvas;
    Canvas::CanvasCamera camera, canvasCamera;
    float zoom;
    Canvas::EntityId id;
    HostScope(CanvasWidget &c, const Canvas::NodeEntity &node, QPointF origin)
        : canvas(c), camera(c.m_camera), canvasCamera(c.m_hostCanvasCamera), zoom(Canvas::NodePresentation::zoom),
          id(c.m_hostScopeId) {
        if (!c.m_hostScopeId)
            c.m_hostCanvasCamera = c.m_camera;
        c.m_camera = c.hostCamera(node, origin);
        c.m_hostScopeId = node.getId();
        Canvas::NodePresentation::zoom = 1.f;
    }
    ~HostScope() {
        canvas.m_camera = camera;
        canvas.m_hostCanvasCamera = canvasCamera;
        canvas.m_hostScopeId = id;
        Canvas::NodePresentation::zoom = zoom;
    }
};

namespace {
constexpr int kTearDistance = 12;

std::shared_ptr<Canvas::NodeEntity> hostedNode(const Canvas::CanvasScene &scene, Canvas::EntityId id) {
    auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(id));
    return node && node->isHosted() ? node : nullptr;
}
} // namespace

void CanvasWidget::dispatchHostedPress(const std::shared_ptr<Canvas::NodeEntity> &node, QPointF origin,
                                       QMouseEvent *event) {
    {
        HostScope scope(*this, *node, origin);
        mousePressEvent(event);
    }
    // A header drag of a hosted node does not move it through the world: a docked node is torn
    // off onto the canvas once the pointer travels, a windowed one moves its window.
    if (event->button() == Qt::LeftButton && m_isDraggingEntities) {
        m_isDraggingEntities = false;
        m_draggingInitialPositions.clear();
        const auto world = hostCamera(*node, origin).screenToWorld(float(event->position().x()), float(event->position().y()),
                                                                   float(width()), float(height()));
        m_hostPressLocal = {world.x - node->getBounds().x, world.y - node->getBounds().y};
        m_hostPressPos = event->pos();
        if (node->isInWindow()) {
            // The frameless window moves by its node header; the system move keeps snapping.
            auto *window = hostWindowFor(node->getId());
            if (window && !(window->windowHandle() && window->windowHandle()->startSystemMove())) {
                m_hostWindowDrag = true;
                m_hostWindowDragOffset = event->globalPosition().toPoint() - window->pos();
            }
        } else {
            m_hostTearPending = true;
        }
    }
}

bool CanvasWidget::hostedMousePress(QMouseEvent *event) {
    if (m_hostScopeId)
        return false;
    m_hostTearPending = false;
    if (m_dockResizeId) { // a resize whose release was swallowed
        m_imageRenderer->getNodeUiRenderer().setInteractiveResize(0);
        m_dockResizeId = 0;
    }
    Qt::Edges edges;
    if (auto node = event->button() == Qt::LeftButton ? dockResizeAt(event->position(), &edges) : nullptr) {
        // Dragging a dock panel's free edge resizes it.
        finishInNodeTextEdit();
        m_dockResizeId = node->getId();
        m_dockResizeEdges = edges;
        m_dockResizeStart = event->pos();
        const auto rect = dockTargetRect(*node);
        m_dockResizeStartSize = {rect.width, rect.height};
        m_imageRenderer->getNodeUiRenderer().setInteractiveResize(node->getId(), float(devicePixelRatioF()));
        return true;
    }
    if (auto node = dockedNodeAt(event->position())) {
        m_hostCaptureId = node->getId();
        dispatchHostedPress(node, hostOrigin(*node), event);
        // Menus opened on press swallow the release.
        if (QGuiApplication::mouseButtons() == Qt::NoButton) {
            m_hostCaptureId = 0;
            m_hostTearPending = false;
        }
        return true;
    }
    const auto world = m_camera.screenToWorld(float(event->position().x()), float(event->position().y()), float(width()),
                                              float(height()));
    auto ghost = ghostAt(world);
    if (!ghost || ghost->hitTestPort(world.x, world.y, 18.f))
        return false; // Ports keep the ordinary wire gestures.
    StyledTooltip::hideTooltip();
    if (event->button() == Qt::RightButton) {
        if (!ghost->isSelected())
            m_scene.select(ghost->getId(), true);
        showGhostMenu(ghost, event->globalPosition().toPoint());
        update();
        return true;
    }
    if (event->button() != Qt::LeftButton || (m_currentTool != CanvasTool::Edit && m_currentTool != CanvasTool::Selection))
        return false;
    finishInNodeTextEdit();
    const auto bounds = ghost->ghostBounds();
    if (Canvas::NodeHosting::ghostReturnButton(bounds).contains(world.x - bounds.x, world.y - bounds.y)) {
        returnNodeToCanvas(ghost);
        return true;
    }
    if (event->modifiers() & Qt::ControlModifier)
        m_scene.toggleSelect(ghost->getId());
    else if (event->modifiers() & Qt::ShiftModifier)
        m_scene.select(ghost->getId(), false);
    else if (!ghost->isSelected())
        m_scene.select(ghost->getId(), true);
    m_scene.bringToFront(ghost->getId());
    m_ghostDragId = ghost->getId();
    m_ghostDragStartWorld = world;
    m_ghostDragStartPos = {bounds.x, bounds.y};
    m_dockDragNodeId = ghost->getId();
    setCursor(Qt::ClosedHandCursor);
    update();
    return true;
}

static Qt::CursorShape resizeCursor(Qt::Edges edges) {
    const bool horizontal = edges & (Qt::LeftEdge | Qt::RightEdge), vertical = edges & (Qt::TopEdge | Qt::BottomEdge);
    if (horizontal && vertical)
        return edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge) ? Qt::SizeFDiagCursor
                                                                                                    : Qt::SizeBDiagCursor;
    return horizontal ? Qt::SizeHorCursor : Qt::SizeVerCursor;
}

bool CanvasWidget::hostedMouseMove(QMouseEvent *event) {
    if (m_hostScopeId)
        return false;
    if (m_dockResizeId) {
        if (auto node = hostedNode(m_scene, m_dockResizeId); node && node->dockSlot() != DockSlot::None) {
            const auto delta = event->pos() - m_dockResizeStart;
            float w = float(m_dockResizeStartSize.width()), h = float(m_dockResizeStartSize.height());
            if (m_dockResizeEdges & Qt::RightEdge) w += float(delta.x());
            if (m_dockResizeEdges & Qt::LeftEdge) w -= float(delta.x());
            if (m_dockResizeEdges & Qt::BottomEdge) h += float(delta.y());
            if (m_dockResizeEdges & Qt::TopEdge) h -= float(delta.y());
            if (m_dockResizeEdges & (Qt::LeftEdge | Qt::RightEdge))
                node->setProperty("dock_w", std::to_string(int(std::round(w))));
            if (m_dockResizeEdges & (Qt::TopEdge | Qt::BottomEdge))
                node->setProperty("dock_h", std::to_string(int(std::round(h))));
            layoutHostedNodes();
        }
        setCursor(resizeCursor(m_dockResizeEdges));
        requestFrame();
        return true;
    }
    if (event->buttons() == Qt::NoButton && !m_hostCaptureId) {
        Qt::Edges edges;
        if (dockResizeAt(event->position(), &edges)) {
            if (m_hostHovering) {
                m_hostHovering = false;
                QEvent leave(QEvent::Leave);
                leaveEvent(&leave);
            }
            StyledTooltip::hideTooltip();
            setCursor(resizeCursor(edges));
            return true;
        }
    }
    if (m_hostCaptureId) {
        auto node = hostedNode(m_scene, m_hostCaptureId);
        if (!node) {
            m_hostCaptureId = 0;
            m_hostTearPending = false;
            return false;
        }
        if (!m_hostTearPending) {
            HostScope scope(*this, *node, hostOrigin(*node));
            mouseMoveEvent(event);
            return true;
        }
        if ((event->pos() - m_hostPressPos).manhattanLength() < kTearDistance)
            return true;
        // Tear the docked node off: it returns to the canvas under the pointer and keeps following
        // it as an ordinary drag, so it can be dropped on the canvas or on another dock slot.
        const auto restore = node->restoreBounds();
        const float localX = float(m_hostPressLocal.x()) * restore.width / std::max(1.f, node->getBounds().width);
        const float localY = std::min(float(m_hostPressLocal.y()), 24.f);
        const auto world = m_camera.screenToWorld(float(event->position().x()), float(event->position().y()),
                                                  float(width()), float(height()));
        node->setGhostPosition(world.x - localX, world.y - localY);
        m_hostCaptureId = 0;
        m_hostTearPending = false;
        returnNodeToCanvas(node);
        m_scene.select(node->getId(), true);
        m_isDraggingEntities = true;
        m_dragStartWorldPos = world;
        m_draggingInitialPositions = {{node->getId(), {world.x - localX, world.y - localY}}};
        m_dockDragNodeId = node->getId();
        setCursor(Qt::ClosedHandCursor);
        updateDockTargets(event->pos());
        return false;
    }
    if (m_ghostDragId) {
        auto node = hostedNode(m_scene, m_ghostDragId);
        if (node) {
            const auto world = m_camera.screenToWorld(float(event->position().x()), float(event->position().y()),
                                                      float(width()), float(height()));
            float x = m_ghostDragStartPos.x + world.x - m_ghostDragStartWorld.x;
            float y = m_ghostDragStartPos.y + world.y - m_ghostDragStartWorld.y;
            if (m_snapToGrid) {
                x = std::round(x / 20.f) * 20.f;
                y = std::round(y / 20.f) * 20.f;
            }
            node->setGhostPosition(x, y);
            updateDockTargets(event->pos());
        }
        update();
        return true;
    }
    if (event->buttons() == Qt::NoButton) {
        if (auto node = dockedNodeAt(event->position())) {
            if (m_ghostHoverId) {
                m_ghostHoverId = 0;
                requestFrame();
            }
            if (!m_hostHovering) {
                // Entering a dock panel drops the hover of the canvas node beneath it.
                QEvent leave(QEvent::Leave);
                leaveEvent(&leave);
            }
            m_hostHovering = true;
            HostScope scope(*this, *node, hostOrigin(*node));
            mouseMoveEvent(event);
            return true;
        }
        if (m_hostHovering) {
            // Leaving a dock panel clears the hover state the panel's node picked up.
            m_hostHovering = false;
            QEvent leave(QEvent::Leave);
            leaveEvent(&leave);
        }
        const auto world = m_camera.screenToWorld(float(event->position().x()), float(event->position().y()),
                                                  float(width()), float(height()));
        auto ghost = ghostAt(world);
        const auto id = ghost && !ghost->hitTestPort(world.x, world.y, 14.f) ? ghost->getId() : 0;
        if (id != m_ghostHoverId) {
            m_ghostHoverId = id;
            requestFrame();
            if (id) {
                QEvent leave(QEvent::Leave);
                leaveEvent(&leave);
                StyledTooltip::showTooltip(I18n::text(ghost->isInWindow() ? "Node in a mini-app window" : "Docked node"),
                                           event->globalPosition().toPoint(), TooltipPlacement::AboveCursor,
                                           I18n::text("Double-click"), I18n::text("Return the node to the canvas"));
            }
        }
        if (id) {
            setCursor(Qt::OpenHandCursor);
            return true;
        }
        return false;
    }
    if (m_isDraggingEntities && (event->buttons() & Qt::LeftButton)) {
        if (!m_dockDragNodeId) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(
                m_scene.hitTest(m_dragStartWorldPos.x, m_dragStartWorldPos.y));
            if (node && node->getKind() != Canvas::NodeKind::RerouteDot)
                m_dockDragNodeId = node->getId();
        }
        if (m_dockDragNodeId)
            updateDockTargets(event->pos());
    }
    return false;
}

bool CanvasWidget::hostedMouseRelease(QMouseEvent *event) {
    if (m_hostScopeId)
        return false;
    if (m_dockResizeId) {
        if (event->button() == Qt::LeftButton) {
            m_imageRenderer->getNodeUiRenderer().setInteractiveResize(0);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(m_dockResizeId);
            m_dockResizeId = 0;
            unsetCursor();
            update();
        }
        return true;
    }
    if (m_hostCaptureId) {
        m_hostTearPending = false;
        if (auto node = hostedNode(m_scene, m_hostCaptureId)) {
            HostScope scope(*this, *node, hostOrigin(*node));
            mouseReleaseEvent(event);
        }
        if (event->buttons() == Qt::NoButton)
            m_hostCaptureId = 0;
        return true;
    }
    if (m_ghostDragId) {
        auto node = hostedNode(m_scene, m_ghostDragId);
        const auto slot = m_dockHoverSlot;
        m_ghostDragId = 0;
        clearDockTargets();
        setCursor(Qt::OpenHandCursor);
        if (node && slot != DockSlot::None) {
            // Dropping a ghost on a slot re-docks the node; the ghost stays where the drag began.
            node->setGhostPosition(m_ghostDragStartPos.x, m_ghostDragStartPos.y);
            dockNode(node, slot);
        }
        update();
        return true;
    }
    if (event->button() != Qt::LeftButton)
        return false;
    const auto slot = m_dockHoverSlot;
    auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_dockDragNodeId));
    clearDockTargets();
    if (m_isDraggingEntities && node && slot != DockSlot::None) {
        // The node's canvas place is where its drag began; the rest of the selection keeps its move.
        for (auto it = m_draggingInitialPositions.begin(); it != m_draggingInitialPositions.end(); ++it)
            if (it->id == node->getId()) {
                auto bounds = node->getBounds();
                bounds.x = it->initialPos.x;
                bounds.y = it->initialPos.y;
                m_scene.updateEntityBounds(node->getId(), bounds);
                m_draggingInitialPositions.erase(it);
                break;
            }
        m_activeSmartGuides.clear();
        dockNode(node, slot);
    }
    return false;
}

bool CanvasWidget::hostedDoubleClick(QMouseEvent *event) {
    if (m_hostScopeId)
        return false;
    if (auto node = dockedNodeAt(event->position())) {
        HostScope scope(*this, *node, hostOrigin(*node));
        mouseDoubleClickEvent(event);
        return true;
    }
    const auto world = m_camera.screenToWorld(float(event->position().x()), float(event->position().y()), float(width()),
                                              float(height()));
    auto ghost = ghostAt(world);
    if (!ghost || event->button() != Qt::LeftButton || ghost->hitTestPort(world.x, world.y, 18.f))
        return false;
    m_ghostDragId = 0;
    clearDockTargets();
    returnNodeToCanvas(ghost);
    return true;
}

bool CanvasWidget::hostedWheel(QWheelEvent *event) {
    if (m_hostScopeId)
        return false;
    auto node = dockedNodeAt(event->position());
    if (!node)
        return false;
    {
        HostScope scope(*this, *node, hostOrigin(*node));
        wheelEvent(event);
    }
    // An unhandled wheel over a panel only zoomed its temporary camera; show the canvas zoom again.
    emit zoomChanged(m_camera.getZoom());
    return true;
}

bool CanvasWidget::hostedKey(QKeyEvent *event) {
    if (m_hostScopeId || !m_textController.isActive())
        return false;
    auto node = hostedNode(m_scene, m_textController.getActiveNodeId());
    if (!node)
        return false;
    HostScope scope(*this, *node, hostOrigin(*node));
    if (event->type() == QEvent::KeyPress)
        keyPressEvent(event);
    else
        keyReleaseEvent(event);
    return true;
}

bool CanvasWidget::hostedInputMethod(QInputMethodEvent *event) {
    if (m_hostScopeId || !m_textController.isActive())
        return false;
    auto node = hostedNode(m_scene, m_textController.getActiveNodeId());
    if (!node)
        return false;
    HostScope scope(*this, *node, hostOrigin(*node));
    inputMethodEvent(event);
    return true;
}

void CanvasWidget::routeHostWindowEvent(NodeHostWindow *window, QEvent *event) {
    auto node = hostedNode(m_scene, window->nodeId());
    if (!node || !node->isInWindow())
        return;
    const QPointF origin = mapFromGlobal(window->mapToGlobal(QPoint()));
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (event->type() == QEvent::MouseMove && m_hostWindowDrag) {
            if (mouse->buttons() & Qt::LeftButton) {
                window->move(mouse->globalPosition().toPoint() - m_hostWindowDragOffset);
                return;
            }
            m_hostWindowDrag = false;
        }
        QMouseEvent mapped(event->type(), origin + mouse->position(), mouse->globalPosition(), mouse->button(),
                           mouse->buttons(), mouse->modifiers());
        if (event->type() == QEvent::MouseButtonPress) {
            window->activateWindow();
            m_hostWindowDrag = false;
            dispatchHostedPress(node, origin, &mapped);
        } else {
            HostScope scope(*this, *node, origin);
            if (event->type() == QEvent::MouseButtonRelease) {
                m_hostWindowDrag = false;
                mouseReleaseEvent(&mapped);
            } else if (event->type() == QEvent::MouseButtonDblClick) {
                mouseDoubleClickEvent(&mapped);
            } else {
                mouseMoveEvent(&mapped);
            }
        }
        window->setCursor(cursor());
        break;
    }
    case QEvent::Wheel: {
        auto *wheel = static_cast<QWheelEvent *>(event);
        QWheelEvent mapped(origin + wheel->position(), wheel->globalPosition(), wheel->pixelDelta(), wheel->angleDelta(),
                           wheel->buttons(), wheel->modifiers(), wheel->phase(), wheel->inverted());
        {
            HostScope scope(*this, *node, origin);
            wheelEvent(&mapped);
        }
        emit zoomChanged(m_camera.getZoom());
        break;
    }
    case QEvent::KeyPress:
    case QEvent::KeyRelease: {
        HostScope scope(*this, *node, origin);
        if (event->type() == QEvent::KeyPress)
            keyPressEvent(static_cast<QKeyEvent *>(event));
        else
            keyReleaseEvent(static_cast<QKeyEvent *>(event));
        break;
    }
    case QEvent::InputMethod: {
        HostScope scope(*this, *node, origin);
        inputMethodEvent(static_cast<QInputMethodEvent *>(event));
        break;
    }
    case QEvent::Leave: {
        HostScope scope(*this, *node, origin);
        leaveEvent(event);
        break;
    }
    default:
        break;
    }
    update();
}

void CanvasWidget::routeHostWindowDrag(NodeHostWindow *window, QEvent *event) {
    auto node = hostedNode(m_scene, window->nodeId());
    if (!node || !node->isInWindow()) {
        event->ignore();
        return;
    }
    if (event->type() == QEvent::DragLeave) {
        stopImageDropHover();
        event->accept();
        return;
    }
    auto *drop = static_cast<QDropEvent *>(event);
    const QPointF origin = mapFromGlobal(window->mapToGlobal(QPoint()));
    const QPointF position = origin + drop->position();
    if (event->type() == QEvent::DragEnter) {
        // Same test as the canvas; the hover highlight follows with the moves below.
        if (!drop->mimeData() || !Services::ImageDrop::canAccept(*drop->mimeData())) {
            event->ignore();
            return;
        }
        drop->setDropAction(Qt::CopyAction);
        drop->accept();
        return;
    }
    HostScope scope(*this, *node, origin);
    if (event->type() == QEvent::DragMove) {
        QDragMoveEvent mapped(position.toPoint(), drop->possibleActions(), drop->mimeData(), drop->buttons(), drop->modifiers());
        dragMoveEvent(&mapped);
        drop->setDropAction(mapped.dropAction());
        drop->setAccepted(mapped.isAccepted());
    } else if (event->type() == QEvent::Drop) {
        QDropEvent mapped(position, drop->possibleActions(), drop->mimeData(), drop->buttons(), drop->modifiers());
        dropEvent(&mapped);
        drop->setDropAction(mapped.dropAction());
        drop->setAccepted(mapped.isAccepted());
        window->activateWindow();
    }
    update();
}

QVariant CanvasWidget::hostWindowInputQuery(NodeHostWindow *window, Qt::InputMethodQuery query) const {
    const auto value = inputMethodQuery(query);
    if (query != Qt::ImCursorRectangle)
        return value;
    // The canvas answers in its own pixels; the window wants its own.
    const QPointF origin = mapFromGlobal(window->mapToGlobal(QPoint()));
    return value.toRectF().translated(-origin);
}

} // namespace UI
