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

} // namespace Commands
