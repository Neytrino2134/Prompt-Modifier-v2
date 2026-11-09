#include "ImageOutputLayout.h"
#include "CanvasWidgetSupport.h"

namespace UI {

bool CanvasWidget::beginToolGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    // Edit Tool: the start dot or the tip of an arrow is a handle to re-attach that end.
    // Elsewhere on its line the whole arrow is dragged, carrying the objects it is attached to.
    // The Arrow tool does the same (Ctrl stays the scissors): arrows are on top, so they are grabbed before drawing a new one.
    const bool arrowEdit = (m_currentTool == CanvasTool::Edit && !m_isZPressed) ||
                           (m_currentTool == CanvasTool::Arrow && !(event->modifiers() & Qt::ControlModifier));
    if (arrowEdit && (beginArrowEndDrag(event, worldPos) || beginArrowLineDrag(event, worldPos)))
        return true;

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

        if (auto node = m_scene.getEntity(static_cast<Canvas::EntityId>(property("cutNodeId").toULongLong()));
            node && node->isCutTarget()) {
            auto connections = m_scene.getConnectionsForNode(node->getId());
            if (!connections.empty()) {
                m_commandHistory.executeCommand(std::make_unique<Commands::ChangeConnectionsCommand>(
                    &m_scene, std::move(connections), Commands::ChangeConnectionsCommand::Connections{},
                    "Disconnect Node"));
                Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
                emit statusMessageChanged("Cut all connections of node");
            }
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

    // Reroute Tool: click empty canvas to add a junction, or click a wire to
    // atomically replace it with source -> reroute -> destination.
    if (m_currentTool == CanvasTool::Reroute) {
        // Existing nodes and their ports keep their normal interaction so a
        // reroute can be grabbed and moved while the tool remains selected.
        if (m_scene.hitTest(worldPos.x, worldPos.y))
            return false;

        constexpr float rerouteWidth = 48.0f;
        constexpr float rerouteHeight = 40.0f;
        const Canvas::Point2D topLeft{worldPos.x - rerouteWidth * 0.5f,
                                      worldPos.y - rerouteHeight * 0.5f};
        const auto hitConn = hitTestConnection(worldPos, 14.0f);
        if (!hitConn) {
            spawnNode(Canvas::NodeKind::RerouteDot, topLeft);
            return true;
        }

        const auto nodeId = m_scene.generateId();
        auto reroute = Canvas::NodeFactory::createRerouteDotNode(
            nodeId, topLeft.x, topLeft.y, hitConn->getDataType());
        reroute->setSelected(true);
        auto incoming = std::make_shared<Canvas::ConnectionEntity>(
            m_scene.generateConnectionId(), hitConn->getFromNodeId(), hitConn->getFromPortId(),
            nodeId, "in", hitConn->getDataType());
        auto outgoing = std::make_shared<Canvas::ConnectionEntity>(
            m_scene.generateConnectionId(), nodeId, "out", hitConn->getToNodeId(),
            hitConn->getToPortId(), hitConn->getDataType());

        m_scene.clearSelection();
        auto command = std::make_unique<Commands::CompositeCommand>("Insert Reroute Dot");
        command->add(std::make_unique<Commands::AddEntitiesCommand>(
            &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{reroute}));
        command->add(std::make_unique<Commands::DeleteConnectionCommand>(&m_scene, hitConn));
        command->add(std::make_unique<Commands::AddConnectionCommand>(&m_scene, incoming));
        command->add(std::make_unique<Commands::AddConnectionCommand>(&m_scene, outgoing));
        m_commandHistory.executeCommand(std::move(command));
        m_hoveredConnectionId = 0;
        Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
        emit statusMessageChanged("Inserted reroute into connection");
        update();
        return true;
    }

    // Arrow Tool: drag from an object (or empty canvas) to draw a mind-map arrow; Ctrl cuts arrows.
    if (m_currentTool == CanvasTool::Arrow)
        return beginArrowGesture(event, worldPos);

    // Rectangle Tool: drag to draw a mark; a mark's border (or the body of a selected one) keeps normal interaction.
    if (m_currentTool == CanvasTool::Rectangle)
        return beginRectangleGesture(event, worldPos);

    // Text Tool: a click on empty canvas places a text frame and opens it for typing; a click on an
    // existing text frame edits it. Other objects keep their normal interaction.
    if (m_currentTool == CanvasTool::Text) {
        // While a text frame is being edited, the first click only finishes that edit.
        if (auto *editor = findChild<QWidget *>("TextFrameEditor", Qt::FindDirectChildrenOnly);
            editor && editor->isVisible()) {
            editor->clearFocus(); // commits and closes the editor
            setFocus();
            return true;
        }
        const qint64 ended = property("textFrameEditEndedMs").toLongLong();
        if (ended && QDateTime::currentMSecsSinceEpoch() - ended < 350) // the press already took the editor's focus
            return true;
        // The Text tool works with the frames themselves too: a press on a frame (or on its resize grip) keeps
        // the normal select / move / resize interaction, and a double click edits the text.
        Canvas::EntityId gripId = 0;
        if (imageResizeHandleAt(worldPos, &gripId)) {
            const auto grip = std::dynamic_pointer_cast<Canvas::ImageEntity>(m_scene.getEntity(gripId));
            if (grip && grip->isTextFrame())
                return false;
        }
        const auto hit = m_scene.hitTest(worldPos.x, worldPos.y);
        if (hit)
            return false;
        // Empty canvas: drag out a new frame; a plain click places one of the default size on release.
        m_isDrawingTextFrame = true;
        m_textFrameStart = m_textFrameEnd = worldPos;
        m_scene.clearSelection();
        refreshArrowOverlay();
        return true;
    }

    // Selection Tool: Always box marquee select
    if (m_currentTool == CanvasTool::Selection) {
        if (!m_scene.hitTest(worldPos.x, worldPos.y) && selectArrowAt(event, worldPos))
            return true;
        // A click on a node header adds it to the selection, or removes it when already selected.
        if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(worldPos.x, worldPos.y));
            node && worldPos.y - node->getBounds().y <= node->getHeaderHeight()) {
            m_scene.toggleSelect(node->getId());
            if (node->isSelected())
                m_scene.bringToFront(node->getId());
            update();
            return true;
        }
        // Shift+click on a nodeless image adds it to the selection, or removes it when already selected.
        if ((event->modifiers() & Qt::ShiftModifier) && !(event->modifiers() & Qt::ControlModifier))
            if (auto image = m_scene.hitTest(worldPos.x, worldPos.y); image && image->getType() == Canvas::EntityType::Image) {
                m_scene.toggleSelect(image->getId());
                update();
                return true;
            }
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
