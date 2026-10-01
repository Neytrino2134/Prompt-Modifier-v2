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

} // namespace Commands
