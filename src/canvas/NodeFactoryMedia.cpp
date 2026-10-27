#include "NodeFactory.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include "core/batch/BatchPrepareNodeState.h"
#include <filesystem>

namespace Canvas {

std::shared_ptr<NodeEntity> NodeFactory::createGeminiChatNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::GeminiChat, "Gemini Chat", Rect{x, y, 400.0f, 640.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::GeminiChat));
    Core::Chat::ChatNodeState state;
    state.style = "general";
    state.model = "flash";
    state.saveToNode(*node);

    node->addInputPort("in_query", "User Query", PortDataType::Text);
    node->addInputPort("in_context_image", "Context Image", PortDataType::Image);
    node->addOutputPort("out_response", "AI Response", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createMediaViewerNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::MediaViewer, "Media Viewer", Rect{x, y, 640.0f, 730.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::MediaViewer));
    node->addInputPort("in_video", "Video", PortDataType::Video);node->addInputPort("in_audio", "Audio", PortDataType::Audio);
    node->addOutputPort("out_video", "Video", PortDataType::Video);node->addOutputPort("out_audio", "Audio", PortDataType::Audio);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createVideoPromptProcessorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::VideoPromptProcessor, "Video Prompt Processor", Rect{x, y, 320.0f, 220.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::VideoPromptProcessor));
    node->setContentText("Camera pan right, cinematic drone motion, 24fps 4k");
    node->addInputPort("in_prompt", "Base Prompt", PortDataType::Text);
    node->addInputPort("in_motion", "Motion Prompt", PortDataType::Text);
    node->addOutputPort("out_video_prompt", "Video Prompt", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createVideoOutputNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::VideoOutput, "Video Output", Rect{x, y, 340.0f, 280.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::VideoOutput));
    node->addInputPort("in_prompt", "Video Prompt", PortDataType::Text);
    node->addInputPort("in_init_frame", "Init Frame", PortDataType::Image);
    node->addOutputPort("out_video", "Rendered Video", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createScriptGeneratorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::ScriptGenerator, "Script Generator",
                                             Rect{x, y, 600.0f, 620.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::ScriptGenerator));
    node->setContentText("Generates story script, scene descriptions and camera cues");
    node->addInputPort("in_idea", "Idea / Story Concept", PortDataType::Text);
    node->addOutputPort("out_script", "Script Text", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createScriptViewerNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::ScriptViewer, "Script Viewer", Rect{x, y, 340.0f, 260.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::ScriptViewer));
    node->addInputPort("in_script", "Script Input", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createVideoEditorNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::VideoEditor, "Video Editor", Rect{x, y, 340.0f, 260.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::VideoEditor));
    node->addInputPort("in_clip_a", "Video A", PortDataType::Image);
    node->addInputPort("in_clip_b", "Video B", PortDataType::Image);
    node->addOutputPort("out_video", "Edited Video", PortDataType::Image);
    return node;
}

} // namespace Canvas
