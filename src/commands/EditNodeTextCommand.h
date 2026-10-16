#pragma once
#include "ICommand.h"
#include "../canvas/NodeEntity.h"
#include "../core/text/NoteNodeState.h"
#include <memory>

namespace Commands {
class EditNodeTextCommand final : public ICommand {
public:
    EditNodeTextCommand(std::shared_ptr<Canvas::NodeEntity> node, std::string text)
        : m_node(std::move(node)), m_connectedOutput(m_node->getKind()==Canvas::NodeKind::ImageOutput && m_node->getProperty("output_live_prompt","0")=="1"),
          m_before(m_connectedOutput?m_node->getProperty("output_local_prompt",""):m_node->getContentText()), m_after(std::move(text)) {}
    void execute() override { apply(m_after); }
    void undo() override { apply(m_before); }
    std::string getName() const override { return "Edit node text"; }
private:
    std::shared_ptr<Canvas::NodeEntity> m_node;
    bool m_connectedOutput;
    void apply(const std::string& text) {
        if(m_connectedOutput)m_node->setProperty("output_local_prompt",text);
        else if(m_node->getKind()==Canvas::NodeKind::Note) {
            auto state=Core::Text::NoteNodeState::fromNode(*m_node);state.text=text;state.saveToNode(*m_node);
        } else m_node->setContentText(text);
    }
    std::string m_before, m_after;
};
}
