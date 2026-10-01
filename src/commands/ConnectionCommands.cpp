#include "ConnectionCommands.h"

namespace Commands {

AddConnectionCommand::AddConnectionCommand(
    Canvas::CanvasScene* scene,
    std::shared_ptr<Canvas::ConnectionEntity> connection
) : m_scene(scene), m_connection(connection) {
}

void AddConnectionCommand::execute() {
    if (m_scene && m_connection) {
        m_scene->addConnection(m_connection);
    }
}

void AddConnectionCommand::undo() {
    if (m_scene && m_connection) {
        m_scene->removeConnection(m_connection->getId());
    }
}

DeleteConnectionCommand::DeleteConnectionCommand(
    Canvas::CanvasScene* scene,
    std::shared_ptr<Canvas::ConnectionEntity> connection
) : m_scene(scene), m_connection(connection) {
}

void DeleteConnectionCommand::execute() {
    if (m_scene && m_connection) {
        m_scene->removeConnection(m_connection->getId());
    }
}

void DeleteConnectionCommand::undo() {
    if (m_scene && m_connection) {
        m_scene->addConnection(m_connection);
    }
}

} // namespace Commands
