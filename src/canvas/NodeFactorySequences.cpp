#include "NodeFactory.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include "core/batch/BatchPrepareNodeState.h"
#include <filesystem>

namespace Canvas {

std::shared_ptr<NodeEntity> NodeFactory::createImageSequenceGeneratorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::ImageSequenceGenerator, "Image Sequence Generator", Rect{x, y, 400.0f, 520.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageSequenceGenerator)
    );
    node->addInputPort("in_prompts", "Prompt Stream", PortDataType::Text);
    node->addInputPort("in_images", "Reference Images", PortDataType::Image);
    node->addOutputPort("out_images", "Frame Images", PortDataType::Image);
    node->addOutputPort("out_prompts", "Scene Prompts", PortDataType::Text);
    node->addOutputPort("out_data", "Sequence Data", PortDataType::Text);

    Core::Sequence::ImageSequenceGeneratorNodeState state;
    state.addFrame(1, "Golden sunrise over misty pine forest");
    state.addFrame(2, "Sun high in the sky illuminating rocky mountain path");
    state.addFrame(3, "Vibrant orange sunset behind jagged snowy peaks");
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createPromptSequenceEditorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::PromptSequenceEditor, "Prompt Sequence Editor", Rect{x, y, 380.0f, 480.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::PromptSequenceEditor)
    );
    node->addInputPort("in_sequence", "Prompts Sequence", PortDataType::Text);
    node->addInputPort("in_prompt", "Base Prompt", PortDataType::Text);
    node->addOutputPort("out_sequence", "Sequence Output", PortDataType::Text);
    node->addOutputPort("out_prompt_data", "Prompt Stream", PortDataType::Text);
    node->addOutputPort("out_all_data", "All Data (JSON)", PortDataType::Text);

    Core::Sequence::PromptSequenceEditorNodeState state;
    state.instruction = "Enhance lighting and atmosphere continuity across scenes";
    state.addSourcePrompt(1, "Scene 1: Morning golden hour, tranquil lake");
    state.addSourcePrompt(2, "Scene 2: Overcast noon with light rain ripples");
    state.addSourcePrompt(3, "Scene 3: Midnight cyberpunk neon reflections on water");
    state.saveToNode(*node);
    return node;
}

} // namespace Canvas
