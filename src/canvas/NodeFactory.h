#pragma once

#include "NodeEntity.h"
#include <memory>

namespace Canvas {

class NodeFactory {
public:
    static std::shared_ptr<NodeEntity> createNode(
        NodeKind kind,
        EntityId id,
        float worldX,
        float worldY,
        const std::string& customTitle = ""
    );

    static std::shared_ptr<NodeEntity> createTextInputNode(EntityId id, float x, float y, const std::string& defaultText = "a cinematic portrait, 8k, detailed, dramatic lighting");
    static std::shared_ptr<NodeEntity> createImageInputNode(EntityId id, float x, float y, const std::string& imagePath = "");
    static std::shared_ptr<NodeEntity> createPromptProcessorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createImageOutputNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createImageEditorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createCharacterCardNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createImageAnalyzerNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createTranslatorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createGeminiChatNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createNoteNode(EntityId id, float x, float y, const std::string& noteText = "Write your prompt notes here...");
    static std::shared_ptr<NodeEntity> createRerouteDotNode(EntityId id, float x, float y, PortDataType dataType = PortDataType::Text);
};

} // namespace Canvas
