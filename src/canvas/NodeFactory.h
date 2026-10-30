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

    static std::shared_ptr<NodeEntity> createTextInputNode(EntityId id, float x, float y, const std::string& defaultText = "");
    static std::shared_ptr<NodeEntity> createImageInputNode(EntityId id, float x, float y, const std::string& imagePath = "");
    static std::shared_ptr<NodeEntity> createImageViewerNode(EntityId id, float x, float y, const std::string& imagePath = "");
    static std::shared_ptr<NodeEntity> createMediaViewerNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createPromptProcessorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createVideoPromptProcessorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createIconConverterNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createImageOutputNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createVideoOutputNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createImageEditorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createImageSequenceGeneratorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createPromptSequenceEditorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createPromptAnalyzerNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createCharacterCardNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createCharacterGeneratorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createCharacterAnalyzerNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createPoseCreatorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createImageAnalyzerNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createTranslatorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createGeminiChatNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createScriptGeneratorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createScriptViewerNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createVideoEditorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createThreeDGeneratorNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createDataReaderNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createDataProtectionNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createNoteNode(EntityId id, float x, float y, const std::string& noteText = "Write your prompt notes here...");
    static std::shared_ptr<NodeEntity> createRerouteDotNode(EntityId id, float x, float y, PortDataType dataType = PortDataType::Text);
    static std::shared_ptr<NodeEntity> createPromptSanitizerNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createComfyWorkflowNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createThreeDViewerNode(EntityId id, float x, float y);
    static std::shared_ptr<NodeEntity> createBatchPrepareNode(EntityId id, float x, float y);
};

} // namespace Canvas
