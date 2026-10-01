#include "NodeFactory.h"

namespace Canvas {

std::shared_ptr<NodeEntity> NodeFactory::createNode(
    NodeKind kind,
    EntityId id,
    float worldX,
    float worldY,
    const std::string& customTitle
) {
    switch (kind) {
        case NodeKind::TextInput:
            return createTextInputNode(id, worldX, worldY);
        case NodeKind::ImageInput:
            return createImageInputNode(id, worldX, worldY);
        case NodeKind::PromptProcessor:
            return createPromptProcessorNode(id, worldX, worldY);
        case NodeKind::ImageOutput:
            return createImageOutputNode(id, worldX, worldY);
        case NodeKind::ImageEditor:
            return createImageEditorNode(id, worldX, worldY);
        case NodeKind::CharacterCard:
            return createCharacterCardNode(id, worldX, worldY);
        case NodeKind::ImageAnalyzer:
            return createImageAnalyzerNode(id, worldX, worldY);
        case NodeKind::Translator:
            return createTranslatorNode(id, worldX, worldY);
        case NodeKind::GeminiChat:
            return createGeminiChatNode(id, worldX, worldY);
        case NodeKind::Note:
            return createNoteNode(id, worldX, worldY);
        case NodeKind::RerouteDot:
            return createRerouteDotNode(id, worldX, worldY);
        default: {
            std::string title = customTitle.empty() ? NodeEntity::getNodeKindName(kind) : customTitle;
            auto node = std::make_shared<NodeEntity>(
                id,
                kind,
                title,
                Rect{worldX, worldY, 260.0f, 180.0f},
                NodeEntity::getDefaultHeaderColor(kind)
            );
            node->addInputPort("in_data", "Input", PortDataType::Any);
            node->addOutputPort("out_data", "Output", PortDataType::Any);
            return node;
        }
    }
}

std::shared_ptr<NodeEntity> NodeFactory::createTextInputNode(EntityId id, float x, float y, const std::string& defaultText) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::TextInput,
        "Text Input",
        Rect{x, y, 280.0f, 160.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::TextInput)
    );
    node->setContentText(defaultText);
    node->addInputPort("in_prefix", "Prefix", PortDataType::Text);
    node->addOutputPort("out_text", "Text", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageInputNode(EntityId id, float x, float y, const std::string& imagePath) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ImageInput,
        "Image Input",
        Rect{x, y, 260.0f, 220.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageInput)
    );
    if (!imagePath.empty()) {
        node->setProperty("image_path", imagePath);
    }
    node->addOutputPort("out_image", "Image", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createPromptProcessorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::PromptProcessor,
        "Prompt Processor",
        Rect{x, y, 300.0f, 200.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::PromptProcessor)
    );
    node->addInputPort("in_prompt", "Base Prompt", PortDataType::Text);
    node->addInputPort("in_modifier", "Modifiers", PortDataType::Modifier);
    node->addInputPort("in_style", "Style / Reference", PortDataType::Text);
    node->addOutputPort("out_prompt", "Prompt Output", PortDataType::Prompt);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageOutputNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ImageOutput,
        "Image Output",
        Rect{x, y, 320.0f, 300.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageOutput)
    );
    node->addInputPort("in_prompt", "Prompt", PortDataType::Prompt);
    node->addInputPort("in_ref_image", "Reference Image", PortDataType::Image);
    node->addOutputPort("out_generated", "Generated Image", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageEditorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ImageEditor,
        "AI Image Editor",
        Rect{x, y, 380.0f, 340.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageEditor)
    );
    node->setContentText("Modify image, change style, inpaint or expand canvas");
    node->addInputPort("in_image_a", "Image A", PortDataType::Image);
    node->addInputPort("in_image_b", "Image B / Blend", PortDataType::Image);
    node->addInputPort("in_prompt", "Edit Prompt", PortDataType::Text);
    node->addInputPort("in_outpaint", "Outpaint Prompt", PortDataType::Text);

    node->addOutputPort("out_image", "Edited Output", PortDataType::Image);
    node->addOutputPort("out_sequence", "Sequence", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createCharacterCardNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::CharacterCard,
        "Character Card",
        Rect{x, y, 320.0f, 260.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::CharacterCard)
    );
    node->setContentText("A charismatic protagonist with cybernetic implants");
    node->setProperty("name", "Cyber Hero");
    node->addInputPort("in_avatar", "Avatar Image", PortDataType::Image);
    node->addInputPort("in_style", "Style Reference", PortDataType::Text);
    node->addOutputPort("out_prompt", "Character Prompt", PortDataType::Prompt);
    node->addOutputPort("out_avatar", "Avatar", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageAnalyzerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ImageAnalyzer,
        "Image Analyzer",
        Rect{x, y, 300.0f, 240.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageAnalyzer)
    );
    node->setContentText("Describe image composition, subjects, colors and lighting in detail");
    node->addInputPort("in_image", "Input Image", PortDataType::Image);
    node->addOutputPort("out_description", "Description", PortDataType::Text);
    node->addOutputPort("out_tags", "Extracted Tags", PortDataType::Modifier);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createTranslatorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::Translator,
        "Translator",
        Rect{x, y, 280.0f, 180.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::Translator)
    );
    node->setContentText("Translate prompt into high-quality English AI prompt keywords");
    node->addInputPort("in_source", "Source Text", PortDataType::Text);
    node->addOutputPort("out_translated", "English Output", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createGeminiChatNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::GeminiChat,
        "Gemini Chat",
        Rect{x, y, 320.0f, 260.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::GeminiChat)
    );
    node->setContentText("You are an expert prompt engineer and creative director.");
    node->addInputPort("in_query", "User Query", PortDataType::Text);
    node->addInputPort("in_context_image", "Context Image", PortDataType::Image);
    node->addOutputPort("out_response", "AI Response", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createNoteNode(EntityId id, float x, float y, const std::string& noteText) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::Note,
        "Note",
        Rect{x, y, 240.0f, 150.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::Note)
    );
    node->setContentText(noteText);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createRerouteDotNode(EntityId id, float x, float y, PortDataType dataType) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::RerouteDot,
        "•",
        Rect{x, y, 32.0f, 32.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::RerouteDot)
    );
    node->setHeaderHeight(32.0f);
    node->addInputPort("in", "", dataType);
    node->addOutputPort("out", "", dataType);
    return node;
}

} // namespace Canvas
