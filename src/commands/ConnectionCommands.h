#pragma once

#include "ICommand.h"
#include "../canvas/CanvasScene.h"
#include "../canvas/ConnectionEntity.h"
#include <memory>

namespace Commands {

class AddConnectionCommand : public ICommand {
public:
    AddConnectionCommand(
        Canvas::CanvasScene* scene,
        std::shared_ptr<Canvas::ConnectionEntity> connection
    );

    void execute() override;
    void undo() override;
    std::string getName() const override { return "Add Connection"; }

private:
    Canvas::CanvasScene* m_scene{nullptr};
    std::shared_ptr<Canvas::ConnectionEntity> m_connection;
};

class DeleteConnectionCommand : public ICommand {
public:
    DeleteConnectionCommand(
        Canvas::CanvasScene* scene,
        std::shared_ptr<Canvas::ConnectionEntity> connection
    );

    void execute() override;
    void undo() override;
    std::string getName() const override { return "Delete Connection"; }

private:
    Canvas::CanvasScene* m_scene{nullptr};
    std::shared_ptr<Canvas::ConnectionEntity> m_connection;
};

// Rewiring or cutting several wires is one user action and one history entry.
class ChangeConnectionsCommand : public ICommand {
public:
    using Connections=std::vector<std::shared_ptr<Canvas::ConnectionEntity>>;
    ChangeConnectionsCommand(Canvas::CanvasScene* scene, Connections removed, Connections added={}, std::string name="Change Connections")
        : m_scene(scene), m_removed(std::move(removed)), m_added(std::move(added)), m_name(std::move(name)) {}
    void execute() override {
        if(!m_scene) return;
        for(const auto& c:m_removed) m_scene->removeConnection(c->getId());
        for(const auto& c:m_added) m_scene->addConnection(c);
    }
    void undo() override {
        if(!m_scene) return;
        for(const auto& c:m_added) m_scene->removeConnection(c->getId());
        for(const auto& c:m_removed) m_scene->addConnection(c);
    }
    std::string getName() const override { return m_name; }
private:
    Canvas::CanvasScene* m_scene; Connections m_removed,m_added; std::string m_name;
};

} // namespace Commands
