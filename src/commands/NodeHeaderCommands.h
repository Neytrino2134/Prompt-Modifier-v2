#pragma once
#include "ICommand.h"
#include "../canvas/CanvasScene.h"

namespace Commands {
class RenameNodeCommand final : public ICommand {
public:
    RenameNodeCommand(std::shared_ptr<Canvas::NodeEntity> node, std::string title)
        : m_node(std::move(node)), m_before(m_node->getTitle()), m_after(std::move(title)) {}
    void execute() override { m_node->setTitle(m_after); }
    void undo() override { m_node->setTitle(m_before); }
    std::string getName() const override { return "Rename node"; }
private:
    std::shared_ptr<Canvas::NodeEntity> m_node;
    std::string m_before, m_after;
};
class CollapseNodeCommand final : public ICommand {
public:
    CollapseNodeCommand(Canvas::CanvasScene* scene, std::shared_ptr<Canvas::NodeEntity> node)
        : m_scene(scene), m_node(std::move(node)), m_before(m_node->isCollapsed()) {}
    void execute() override { apply(!m_before); }
    void undo() override { apply(m_before); }
    std::string getName() const override { return "Collapse node"; }
private:
    void apply(bool collapsed) {
        m_node->setCollapsed(collapsed);
        m_scene->updateEntityBounds(m_node->getId(), m_node->getBounds());
    }
    Canvas::CanvasScene* m_scene;
    std::shared_ptr<Canvas::NodeEntity> m_node;
    bool m_before;
};
}
