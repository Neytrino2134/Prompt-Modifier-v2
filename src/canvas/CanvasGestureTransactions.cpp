#include <QScopeGuard>
#include <iostream>
#include "../serialization/SceneSerializer.h"
#include "CanvasWidgetSupport.h"
#include <QTemporaryDir>
#include "services/ImageDrop.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QEventLoop>

namespace UI {

void CanvasWidget::finishConnectionGesture() {
    if (m_detachedConnection) {
        m_commandHistory.executeCommand(std::make_unique<Commands::ChangeConnectionsCommand>(
            &m_scene, Commands::ChangeConnectionsCommand::Connections{m_detachedConnection},
            Commands::ChangeConnectionsCommand::Connections{}, "Disconnect Wire"));
        m_detachedConnection.reset();
    }
    m_isConnecting = false;
}

void CanvasWidget::finishNodeGeometryGesture() {
    if (m_isResizingNode) {
        m_imageRenderer->getNodeUiRenderer().setInteractiveResize(0);
        if (auto entity = m_scene.getEntity(m_resizingNodeId)) {
            const auto after = entity->getBounds();
            if (after.width != m_resizeInitialBounds.width || after.height != m_resizeInitialBounds.height)
                m_commandHistory.executeCommand(std::make_unique<Commands::ResizeEntityCommand>(
                    &m_scene, m_resizingNodeId, m_resizeInitialBounds, after));
        }
        m_isResizingNode = false;
        m_resizingNodeId = 0;
        m_imageResizeHandle = 0;
    }
    if (m_isDraggingEntities) {
        m_isDraggingEntities = false;
        m_activeSmartGuides.clear();

        // Record a single MoveEntitiesCommand for undo/redo
        std::vector<Commands::EntityMoveDelta> moves;
        for (const auto &item : m_draggingInitialPositions) {
            auto entity = m_scene.getEntity(item.id);
            if (entity) {
                Canvas::Point2D endPos{entity->getBounds().x, entity->getBounds().y};
                if (std::abs(endPos.x - item.initialPos.x) > 0.1f ||
                    std::abs(endPos.y - item.initialPos.y) > 0.1f) {
                    moves.push_back({item.id, item.initialPos, endPos});
                }
            }
        }

        // Dropping into a group frame or pulling a node out of one is undone with the move.
        if (auto groups = takeGroupGestureCommand(!moves.empty())) {
            auto command = std::make_unique<Commands::CompositeCommand>(groups->getName());
            command->add(std::move(groups));
            if (!moves.empty())
                command->add(std::make_unique<Commands::MoveEntitiesCommand>(&m_scene, std::move(moves)));
            m_commandHistory.executeCommand(std::move(command));
        } else if (!moves.empty()) {
            m_commandHistory.executeCommand(
                std::make_unique<Commands::MoveEntitiesCommand>(&m_scene, std::move(moves)));
        }
        m_draggingInitialPositions.clear();
    }
}

} // namespace UI
