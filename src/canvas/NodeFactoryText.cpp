#include "NodeFactory.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include "core/batch/BatchPrepareNodeState.h"
#include <filesystem>

namespace Canvas {

std::shared_ptr<NodeEntity> NodeFactory::createTextInputNode(EntityId id, float x, float y,
                                                             const std::string &defaultText) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::TextInput, "Text Input", Rect{x, y, 640.0f, 480.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::TextInput));
    node->setContentText(defaultText);
    node->addOutputPort("out_text", "Text", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createPromptProcessorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::PromptProcessor, "Prompt Processor",
                                             Rect{x, y, 640.0f, 620.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::PromptProcessor));
    node->addInputPort("in_prompt", "Base Prompt", PortDataType::Text);
    node->addInputPort("in_modifier", "Modifiers", PortDataType::Text);
    node->addInputPort("in_style", "Style / Reference", PortDataType::Text);
    node->addInputPort("in_image", "Image Input", PortDataType::Image); // Multiview tab only
    node->addOutputPort("out_prompt", "Prompt Output", PortDataType::Text);
    node->addOutputPort("out_image", "Image Output", PortDataType::Image); // Multiview tab only

    Core::Text::PromptProcessorNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageAnalyzerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::ImageAnalyzer, "Image Analyzer",
                                             Rect{x, y, 340.0f, 480.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::ImageAnalyzer));
    node->addInputPort("in_image", "Input Image", PortDataType::Image);
    node->addOutputPort("out_description", "Description", PortDataType::Text);
    node->addOutputPort("out_tags", "Extracted Tags", PortDataType::Text);

    Core::Text::ImageAnalyzerNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createTranslatorNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::Translator, "Translator", Rect{x, y, 340.0f, 380.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::Translator));
    node->addInputPort("in_source", "Source Text", PortDataType::Text);
    node->addOutputPort("out_translated", "Translated Prompt", PortDataType::Text);

    Core::Text::TranslatorNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createPromptAnalyzerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::PromptAnalyzer, "Prompt Analyzer",
                                             Rect{x, y, 360.0f, 540.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::PromptAnalyzer));
    node->addInputPort("in_prompt", "Prompt", PortDataType::Text);
    node->addOutputPort("out_optimized", "Optimized Prompt", PortDataType::Text);
    node->addOutputPort("out_environment", "Environment", PortDataType::Text);
    node->addOutputPort("out_characters", "Characters", PortDataType::Text);
    node->addOutputPort("out_action", "Action", PortDataType::Text);
    node->addOutputPort("out_emotion", "Emotion", PortDataType::Text);
    node->addOutputPort("out_style", "Style", PortDataType::Text);

    Core::Text::PromptAnalyzerNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createDataReaderNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::DataReader, "Data Reader", Rect{x, y, 360.0f, 420.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::DataReader));
    node->addInputPort("in_data", "Data Stream", PortDataType::Any);
    node->addOutputPort("out_data", "Data Stream", PortDataType::Any);
    node->addOutputPort("out_text", "Text Data", PortDataType::Text);
    node->addOutputPort("out_images", "Images", PortDataType::Image);node->addOutputPort("out_video", "Video", PortDataType::Video);node->addOutputPort("out_audio", "Audio", PortDataType::Audio);

    Core::Text::DataReaderNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createDataProtectionNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::DataProtection, "Data Protection / Lounge",
                                             Rect{x, y, 300.0f, 200.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::DataProtection));
    node->setContentText("Session data protection, mini-games & relaxation lounge");
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createNoteNode(EntityId id, float x, float y,
                                                        const std::string &noteText) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::Note, "Note", Rect{x, y, 640.0f, 780.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::Note));
    node->addInputPort("in_prompt_data", "Sequence Prompts", PortDataType::Text);
    node->addOutputPort("out_note", "Note Text", PortDataType::Text);
    node->addOutputPort("out_images", "Nested images", PortDataType::Image);

    Core::Text::NoteNodeState state;
    state.text = noteText;
    state.saveToNode(*node);
    node->setContentText(noteText);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createPromptSanitizerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::PromptSanitizer, "Prompt Sanitizer",
                                             Rect{x, y, 300.0f, 220.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::PromptSanitizer));
    node->addInputPort("in_prompt", "Source Prompt", PortDataType::Text);
    node->addOutputPort("out_sanitized", "Sanitized Prompt", PortDataType::Text);

    Core::Text::PromptSanitizerNodeState state;
    state.saveToNode(*node);
    return node;
}

} // namespace Canvas
