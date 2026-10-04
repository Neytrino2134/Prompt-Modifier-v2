#pragma once
#include "ICommand.h"
#include "../canvas/NodeEntity.h"
#include <memory>

namespace Commands {
class EditNodeTextCommand final : public ICommand {
public:
    EditNodeTextCommand(std::shared_ptr<Canvas::NodeEntity> node, std::string text)
        : m_node(std::move(node)), m_before(m_node->getContentText()), m_after(std::move(text)) {}
    void execute() override { m_node->setContentText(m_after); }
    void undo() override { m_node->setContentText(m_before); }
    std::string getName() const override { return "Edit node text"; }
private:
    std::shared_ptr<Canvas::NodeEntity> m_node;
    std::string m_before, m_after;
};
}
