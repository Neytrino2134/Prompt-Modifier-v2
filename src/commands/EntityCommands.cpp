#include "EntityCommands.h"

namespace Commands {

AddEntitiesCommand::AddEntitiesCommand(Canvas::CanvasScene* scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>> entities)
    : m_scene(scene), m_entities(std::move(entities)) {
}

void AddEntitiesCommand::execute() {
    if (!m_scene) return;
    for (auto& entity : m_entities) {
        m_scene->addEntity(entity);
    }
}

void AddEntitiesCommand::undo() {
    if (!m_scene) return;
    std::vector<Canvas::EntityId> ids;
    ids.reserve(m_entities.size());
    for (auto& entity : m_entities) {
        ids.push_back(entity->getId());
    }
    m_scene->removeEntities(ids);
}

DeleteEntitiesCommand::DeleteEntitiesCommand(Canvas::CanvasScene* scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>> entities)
    : m_scene(scene), m_entities(std::move(entities)) {
    std::unordered_set<Canvas::ConnectionId> captured;
    for(const auto& entity : m_entities) {
        m_zOrders.push_back(entity->getZOrder());
        if(m_scene) for(const auto& connection : m_scene->getConnectionsForNode(entity->getId()))
            if(captured.insert(connection->getId()).second) m_connections.push_back(connection);
    }
}

void DeleteEntitiesCommand::execute() {
    if (!m_scene) return;
    std::vector<Canvas::EntityId> ids;
    ids.reserve(m_entities.size());
    for (auto& entity : m_entities) {
        ids.push_back(entity->getId());
    }
    m_scene->removeEntities(ids);
}

void DeleteEntitiesCommand::undo() {
    if (!m_scene) return;
    for (size_t i=0; i<m_entities.size(); ++i) {
        m_scene->addEntity(m_entities[i]);
        m_entities[i]->setZOrder(m_zOrders[i]);
    }
    for(const auto& connection : m_connections) m_scene->addConnection(connection);
}

MoveEntitiesCommand::MoveEntitiesCommand(Canvas::CanvasScene* scene, std::vector<EntityMoveDelta> moves)
    : m_scene(scene), m_moves(std::move(moves)) {
}

void MoveEntitiesCommand::execute() {
    if (!m_scene) return;
    for (const auto& move : m_moves) {
        auto entity = m_scene->getEntity(move.id);
        if (entity) {
            Canvas::Rect b = entity->getBounds();
            b.x = move.newPos.x;
            b.y = move.newPos.y;
            m_scene->updateEntityBounds(move.id, b);
        }
    }
}

void MoveEntitiesCommand::undo() {
    if (!m_scene) return;
    for (const auto& move : m_moves) {
        auto entity = m_scene->getEntity(move.id);
        if (entity) {
            Canvas::Rect b = entity->getBounds();
            b.x = move.oldPos.x;
            b.y = move.oldPos.y;
            m_scene->updateEntityBounds(move.id, b);
        }
    }
}

} // namespace Commands
