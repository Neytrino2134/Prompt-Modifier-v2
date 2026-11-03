#pragma once

#include "ICommand.h"
#include "../canvas/CanvasScene.h"
#include <vector>
#include <memory>

namespace Commands {

class AddEntitiesCommand : public ICommand {
public:
    AddEntitiesCommand(Canvas::CanvasScene* scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>> entities);

    void execute() override;
    void undo() override;
    std::string getName() const override { return "Add Entities"; }

private:
    Canvas::CanvasScene* m_scene{nullptr};
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> m_entities;
};

class DeleteEntitiesCommand : public ICommand {
public:
    DeleteEntitiesCommand(Canvas::CanvasScene* scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>> entities);

    void execute() override;
    void undo() override;
    std::string getName() const override { return "Delete Entities"; }

private:
    Canvas::CanvasScene* m_scene{nullptr};
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> m_entities;
    std::vector<std::shared_ptr<Canvas::ConnectionEntity>> m_connections;
    std::vector<float> m_zOrders;
};

struct EntityMoveDelta {
    Canvas::EntityId id;
    Canvas::Point2D oldPos;
    Canvas::Point2D newPos;
};

class MoveEntitiesCommand : public ICommand {
public:
    MoveEntitiesCommand(Canvas::CanvasScene* scene, std::vector<EntityMoveDelta> moves);

    void execute() override;
    void undo() override;
    std::string getName() const override { return "Move Entities"; }

private:
    Canvas::CanvasScene* m_scene{nullptr};
    std::vector<EntityMoveDelta> m_moves;
};

class ResizeEntityCommand : public ICommand {
public:
    ResizeEntityCommand(Canvas::CanvasScene* scene, Canvas::EntityId id, Canvas::Rect before, Canvas::Rect after)
        : m_scene(scene), m_id(id), m_before(before), m_after(after) {}
    void execute() override { if(m_scene) m_scene->updateEntityBounds(m_id,m_after); }
    void undo() override { if(m_scene) m_scene->updateEntityBounds(m_id,m_before); }
    std::string getName() const override { return "Resize Node"; }
private:
    Canvas::CanvasScene* m_scene; Canvas::EntityId m_id; Canvas::Rect m_before,m_after;
};
class CollapseNodeCommand : public ICommand {
public:
    CollapseNodeCommand(Canvas::CanvasScene* scene, const std::shared_ptr<Canvas::NodeEntity>& node)
        : m_scene(scene), m_id(node->getId()), m_before(node->isCollapsed()) {}
    void execute() override { apply(!m_before); }
    void undo() override { apply(m_before); }
    std::string getName() const override { return "Collapse / Expand Node"; }
private:
    Canvas::CanvasScene* m_scene; Canvas::EntityId m_id; bool m_before;
    void apply(bool collapsed) {
        if(!m_scene) return;
        if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene->getEntity(m_id))) {
            node->setCollapsed(collapsed); node->markDirty(); m_scene->updateEntityBounds(m_id,node->getBounds());
        }
    }
};

// Group membership edits swap the whole group list; positions are recorded separately.
class SetGroupsCommand : public ICommand {
public:
    SetGroupsCommand(Canvas::CanvasScene* scene, std::vector<Canvas::NodeGroup> before,
                     std::vector<Canvas::NodeGroup> after, std::string name)
        : m_scene(scene), m_before(std::move(before)), m_after(std::move(after)), m_name(std::move(name)) {}
    void execute() override { if(m_scene) m_scene->setGroups(m_after); }
    void undo() override { if(m_scene) m_scene->setGroups(m_before); }
    std::string getName() const override { return m_name; }
private:
    Canvas::CanvasScene* m_scene; std::vector<Canvas::NodeGroup> m_before,m_after; std::string m_name;
};

class SetNodeHeaderHiddenCommand : public ICommand {
public:
    SetNodeHeaderHiddenCommand(Canvas::CanvasScene* scene,const std::shared_ptr<Canvas::NodeEntity>& node,bool hidden)
        : m_scene(scene),m_id(node->getId()),m_before(node->isHeaderHidden()),m_after(hidden) {}
    void execute() override { apply(m_after); }
    void undo() override { apply(m_before); }
    std::string getName() const override { return "Hide / Show Node Panel"; }
private:
    Canvas::CanvasScene* m_scene; Canvas::EntityId m_id; bool m_before,m_after;
    void apply(bool hidden) {
        if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene->getEntity(m_id))) {
            node->setHeaderHidden(hidden);m_scene->updateEntityBounds(m_id,node->getBounds());
        }
    }
};
} // namespace Commands
