#include "NodeFactory.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include "core/batch/BatchPrepareNodeState.h"
#include <filesystem>

namespace Canvas {

std::shared_ptr<NodeEntity> NodeFactory::createNode(NodeKind kind, EntityId id, float worldX, float worldY,
                                                    const std::string &customTitle) {
    auto result = [&]() -> std::shared_ptr<NodeEntity> {
        switch (kind) {
        case NodeKind::TextInput:
            return createTextInputNode(id, worldX, worldY);
        case NodeKind::ImageInput:
            return createImageInputNode(id, worldX, worldY);
        case NodeKind::ImageViewer:
            return createImageViewerNode(id, worldX, worldY);
        case NodeKind::MediaViewer:
            return createMediaViewerNode(id, worldX, worldY);
        case NodeKind::PromptProcessor:
            return createPromptProcessorNode(id, worldX, worldY);
        case NodeKind::VideoPromptProcessor:
            return createVideoPromptProcessorNode(id, worldX, worldY);
        case NodeKind::ImageOutput:
            return createImageOutputNode(id, worldX, worldY);
        case NodeKind::VideoOutput:
            return createVideoOutputNode(id, worldX, worldY);
        case NodeKind::ImageEditor:
            return createImageEditorNode(id, worldX, worldY);
        case NodeKind::ImageSequenceGenerator:
            return createImageSequenceGeneratorNode(id, worldX, worldY);
        case NodeKind::PromptSequenceEditor:
            return createPromptSequenceEditorNode(id, worldX, worldY);
        case NodeKind::PromptAnalyzer:
            return createPromptAnalyzerNode(id, worldX, worldY);
        case NodeKind::CharacterCard:
            return createCharacterCardNode(id, worldX, worldY);
        case NodeKind::CharacterGenerator:
            return createCharacterGeneratorNode(id, worldX, worldY);
        case NodeKind::CharacterAnalyzer:
            return createCharacterAnalyzerNode(id, worldX, worldY);
        case NodeKind::PoseCreator:
            return createPoseCreatorNode(id, worldX, worldY);
        case NodeKind::ImageAnalyzer:
            return createImageAnalyzerNode(id, worldX, worldY);
        case NodeKind::Translator:
            return createTranslatorNode(id, worldX, worldY);
        case NodeKind::GeminiChat:
            return createGeminiChatNode(id, worldX, worldY);
        case NodeKind::ScriptGenerator:
            return createScriptGeneratorNode(id, worldX, worldY);
        case NodeKind::ScriptViewer:
            return createScriptViewerNode(id, worldX, worldY);
        case NodeKind::VideoEditor:
            return createVideoEditorNode(id, worldX, worldY);
        case NodeKind::ThreeDGenerator:
            return createThreeDGeneratorNode(id, worldX, worldY);
        case NodeKind::DataReader:
            return createDataReaderNode(id, worldX, worldY);
        case NodeKind::DataProtection:
            return createDataProtectionNode(id, worldX, worldY);
        case NodeKind::Note:
            return createNoteNode(id, worldX, worldY);
        case NodeKind::RerouteDot:
            return createRerouteDotNode(id, worldX, worldY);
        case NodeKind::PromptSanitizer:
            return createPromptSanitizerNode(id, worldX, worldY);
        case NodeKind::ComfyWorkflow:
            return createComfyWorkflowNode(id, worldX, worldY);
        case NodeKind::ThreeDViewer:
            return createThreeDViewerNode(id, worldX, worldY);
        case NodeKind::BatchPrepare:
            return createBatchPrepareNode(id, worldX, worldY);
        case NodeKind::IconConverter:
            return createIconConverterNode(id, worldX, worldY);
        default: {
            std::string title = customTitle.empty() ? NodeEntity::getNodeKindName(kind) : customTitle;
            auto node = std::make_shared<NodeEntity>(id, kind, title, Rect{worldX, worldY, 260.0f, 180.0f},
                                                     NodeEntity::getDefaultHeaderColor(kind));
            node->addInputPort("in_data", "Input", PortDataType::Any);
            node->addOutputPort("out_data", "Output", PortDataType::Any);
            return node;
        }
        }
    }();
    if (result && !customTitle.empty())
        result->setTitle(customTitle);
    return result;
}

std::shared_ptr<NodeEntity> NodeFactory::createRerouteDotNode(EntityId id, float x, float y,
                                                              PortDataType dataType) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::RerouteDot, "•", Rect{x, y, 80.0f, 40.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::RerouteDot));
    node->setHeaderHeight(40.0f);
    node->addInputPort("in", "", dataType);
    node->addOutputPort("out", "", dataType);
    return node;
}

} // namespace Canvas
