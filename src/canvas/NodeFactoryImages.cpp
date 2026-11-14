#include "services/ModelCatalog.h"
#include "NodeFactory.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include "core/batch/BatchPrepareNodeState.h"
#include <filesystem>

namespace Canvas {

std::shared_ptr<NodeEntity> NodeFactory::createImageInputNode(EntityId id, float x, float y,
                                                              const std::string &imagePath) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::ImageInput, "Image Input", Rect{x, y, 640.0f, 960.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::ImageInput));
    if (!imagePath.empty()) {
        node->setImagePathA(imagePath);
        node->setProperty("image_path", imagePath);
    }
    node->setImageInputMode(0); // Original collection by default
    node->setGridRows(2);
    node->setGridCols(2);
    node->setCropBounds(0.0f, 0.0f, 1.0f, 1.0f);
    node->setAssetName("Asset_Name");
    node->setIncludeOriginal(false);
    node->addInputPort("in_image","Images",PortDataType::Image);
    node->addOutputPort("out_image", "Image", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageViewerNode(EntityId id, float x, float y,
                                                               const std::string &imagePath) {
    std::string title = "Image Viewer";
    if (!imagePath.empty()) {
        try {
            std::filesystem::path p(imagePath);
            std::string fn = p.filename().string();
            if (!fn.empty())
                title = fn;
        } catch (...) {
            title = "Image Viewer";
        }
    }

    auto node = std::make_shared<NodeEntity>(id, NodeKind::ImageViewer, title, Rect{x, y, 640.0f, 520.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::ImageViewer));
    node->addOutputPort("out_text","Text",PortDataType::Text);
    if (!imagePath.empty()) {
        node->setImagePathA(imagePath);
        node->setProperty("image_path", imagePath);
    }
    node->addOutputPort("out_image", "Image", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createIconConverterNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::IconConverter, "Icon Converter", Rect{x, y, 640.0f, 540.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::IconConverter));
    node->setProperty("icon_sharpen", "1");
    node->setProperty("icon_connected", "[]");
    node->addInputPort("in_image", "Images", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageOutputNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::ImageOutput, "Image Output", Rect{x, y, 640.0f, 960.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::ImageOutput));
    const auto model=Services::Models::normalize(QSettings("PromptModifier2","PromptModifierApp").value("models/default_image","gemini-nano-banana-2.1").toString());
    node->setModel(model.toStdString());
    node->setAspectRatio("1:1");
    node->setResolution("1K");
    node->setProperty("provider",Services::Models::provider(model).toStdString());
    node->setProperty("quality", "high");
    node->setProperty("output_format", "png");
    node->addInputPort("in_prompt", "Prompt", PortDataType::Text);
    node->addInputPort("in_image", "Reference Images", PortDataType::Image);
    node->addOutputPort("out_generated", "Generated Image", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageEditorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::ImageEditor, "AI Image Editor",
                                             Rect{x, y, 1260.0f, 960.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::ImageEditor));
    const auto model=Services::Models::normalize(QSettings("PromptModifier2","PromptModifierApp").value("models/default_editor","gemini-nano-banana-2.1").toString());
    node->setModel(model.toStdString());
    node->setProperty("provider",Services::Models::provider(model).toStdString());
    node->setAspectRatio("1:1");
    node->setResolution("1K");
    node->setSequenceMode(false);
    node->setSequenceFrameCount(12);
    node->setAutoInsertIntoNode(true);
    node->setAutoDownload(true); // new editors save their results by default
    node->setContentText("");

    node->addInputPort("in_image_a", "Input Images", PortDataType::Image);
    node->addInputPort("in_image_b", "Input B (Style/Mask)", PortDataType::Image);
    node->addInputPort("in_prompt", "Prompt Stream", PortDataType::Text);

    node->addOutputPort("out_image", "Edited Output", PortDataType::Image);
    node->addOutputPort("out_sequence", "Sequence Pack", PortDataType::Image);
    node->addOutputPort("out_history", "Generation History", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createComfyWorkflowNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::ComfyWorkflow, "ComfyUI Workflow",
                                             Rect{x, y, 340.0f, 280.0f},
                                             DirectX::XMFLOAT4{0.11f, 0.38f, 0.30f, 1.0f});
    node->setContentText("");
    node->setProperty("comfy_server_url", "http://127.0.0.1:8188");
    node->setProperty("comfy_workflow_name", "");
    node->setProperty("comfy_workflow_json", "");
    node->setProperty("comfy_output_nodes", "");
    node->setProperty("comfy_image_bindings", "{}");
    node->setProperty("comfy_outputs", "[]");
    node->setProperty("comfy_prompt_binding_node", "");
    node->setProperty("comfy_prompt_binding_input", "");
    node->setProperty("comfy_use_workflow_prompt", "true");
    node->setProperty("comfy_status", "idle");
    node->setProperty("comfy_error", "");

    node->addInputPort("in_prompt", "Prompt", PortDataType::Text);
    node->addInputPort("in_image_a", "Image A", PortDataType::Image);
    node->addInputPort("in_image_b", "Image B", PortDataType::Image);
    node->addInputPort("in_mask", "Mask", PortDataType::Image);
    node->addOutputPort("out_image", "Output Image", PortDataType::Image);
    node->addOutputPort("out_images", "Image List", PortDataType::Image);
    return node;
}

} // namespace Canvas

