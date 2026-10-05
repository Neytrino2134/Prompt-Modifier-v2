#include "NodeFactory.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include "core/batch/BatchPrepareNodeState.h"
#include <filesystem>

namespace Canvas {

std::shared_ptr<NodeEntity> NodeFactory::createNode(
    NodeKind kind,
    EntityId id,
    float worldX,
    float worldY,
    const std::string& customTitle
) {
    auto result=[&]() -> std::shared_ptr<NodeEntity> {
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
    }();
    if(result && !customTitle.empty())result->setTitle(customTitle);
    return result;
}

std::shared_ptr<NodeEntity> NodeFactory::createTextInputNode(EntityId id, float x, float y, const std::string& defaultText) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::TextInput,
        "Text Input",
        Rect{x, y, 380.0f, 240.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::TextInput)
    );
    node->setContentText(defaultText);
    node->addOutputPort("out_text", "Text", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageInputNode(EntityId id, float x, float y, const std::string& imagePath) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ImageInput,
        "Image Input",
        Rect{x, y, 460.0f, 640.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageInput)
    );
    if (!imagePath.empty()) {
        node->setImagePathA(imagePath);
        node->setProperty("image_path", imagePath);
    }
    node->setImageInputMode(3); // MultipleGrid by default
    node->setGridRows(2);
    node->setGridCols(2);
    node->setCropBounds(0.0f, 0.0f, 1.0f, 1.0f);
    node->setAssetName("Asset_Name");
    node->setIncludeOriginal(true);
    node->addOutputPort("out_image", "Image", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageViewerNode(EntityId id, float x, float y, const std::string& imagePath) {
    std::string title = "Image Viewer";
    if (!imagePath.empty()) {
        try {
            std::filesystem::path p(imagePath);
            std::string fn = p.filename().string();
            if (!fn.empty()) title = fn;
        } catch (...) {
            title = "Image Viewer";
        }
    }

    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ImageViewer,
        title,
        Rect{x, y, 320.0f, 260.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageViewer)
    );
    if (!imagePath.empty()) {
        node->setImagePathA(imagePath);
        node->setProperty("image_path", imagePath);
    }
    node->addInputPort("in_image", "Image", PortDataType::Image);
    node->addOutputPort("out_image", "Image", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createPromptProcessorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::PromptProcessor,
        "Prompt Processor",
        Rect{x, y, 360.0f, 400.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::PromptProcessor)
    );
    node->addInputPort("in_prompt", "Base Prompt", PortDataType::Text);
    node->addInputPort("in_modifier", "Modifiers", PortDataType::Text);
    node->addInputPort("in_style", "Style / Reference", PortDataType::Text);
    node->addOutputPort("out_prompt", "Prompt Output", PortDataType::Text);

    Core::Text::PromptProcessorNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageOutputNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ImageOutput,
        "Image Output",
        Rect{x, y, 380.0f, 530.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageOutput)
    );
    node->setModel("gemini-2.5-flash-image");
    node->setAspectRatio("1:1");
    node->setResolution("1K");
    node->setProperty("provider", "gemini");
    node->setProperty("quality", "high");
    node->setProperty("output_format", "png");
    node->addInputPort("in_prompt", "Prompt", PortDataType::Text);
    node->addOutputPort("out_generated", "Generated Image", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageEditorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ImageEditor,
        "AI Image Editor",
        Rect{x, y, 1040.0f, 700.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageEditor)
    );
    node->setModel("gemini-3-pro-image-preview");
    node->setAspectRatio("1:1");
    node->setResolution("1K");
    node->setSequenceMode(false);
    node->setSequenceFrameCount(12);
    node->setAutoInsertIntoNode(true);
    node->setContentText("");

    node->addInputPort("in_image_a", "Input Images", PortDataType::Image);
    node->addInputPort("in_image_b", "Input B (Style/Mask)", PortDataType::Image);
    node->addInputPort("in_prompt", "Prompt Stream", PortDataType::Text);

    node->addOutputPort("out_image", "Edited Output", PortDataType::Image);
    node->addOutputPort("out_sequence", "Sequence Pack", PortDataType::Image);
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
    node->addOutputPort("out_prompt", "Character Prompt", PortDataType::Text);
    node->addOutputPort("out_avatar", "Avatar", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createImageAnalyzerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ImageAnalyzer,
        "Image Analyzer",
        Rect{x, y, 340.0f, 480.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ImageAnalyzer)
    );
    node->addInputPort("in_image", "Input Image", PortDataType::Image);
    node->addOutputPort("out_description", "Description", PortDataType::Text);
    node->addOutputPort("out_tags", "Extracted Tags", PortDataType::Text);

    Core::Text::ImageAnalyzerNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createTranslatorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::Translator,
        "Translator",
        Rect{x, y, 340.0f, 380.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::Translator)
    );
    node->addInputPort("in_source", "Source Text", PortDataType::Text);
    node->addOutputPort("out_translated", "Translated Prompt", PortDataType::Text);

    Core::Text::TranslatorNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createGeminiChatNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::GeminiChat,
        "Gemini Chat",
        Rect{x, y, 400.0f, 640.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::GeminiChat)
    );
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
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::MediaViewer, "Media Viewer", Rect{x, y, 320.0f, 240.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::MediaViewer)
    );
    node->addInputPort("in_media", "Media Input", PortDataType::Image);
    node->addOutputPort("out_media", "Media Output", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createVideoPromptProcessorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::VideoPromptProcessor, "Video Prompt Processor", Rect{x, y, 320.0f, 220.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::VideoPromptProcessor)
    );
    node->setContentText("Camera pan right, cinematic drone motion, 24fps 4k");
    node->addInputPort("in_prompt", "Base Prompt", PortDataType::Text);
    node->addInputPort("in_motion", "Motion Prompt", PortDataType::Text);
    node->addOutputPort("out_video_prompt", "Video Prompt", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createVideoOutputNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::VideoOutput, "Video Output", Rect{x, y, 340.0f, 280.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::VideoOutput)
    );
    node->addInputPort("in_prompt", "Video Prompt", PortDataType::Text);
    node->addInputPort("in_init_frame", "Init Frame", PortDataType::Image);
    node->addOutputPort("out_video", "Rendered Video", PortDataType::Image);
    return node;
}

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

std::shared_ptr<NodeEntity> NodeFactory::createPromptAnalyzerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::PromptAnalyzer, "Prompt Analyzer", Rect{x, y, 360.0f, 540.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::PromptAnalyzer)
    );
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

std::shared_ptr<NodeEntity> NodeFactory::createCharacterGeneratorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::CharacterGenerator, "Character Generator", Rect{x, y, 340.0f, 280.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::CharacterGenerator)
    );
    node->setContentText("Generate consistent character sheets with multiple viewpoints");
    node->addInputPort("in_concept", "Concept", PortDataType::Text);
    node->addOutputPort("out_sheet", "Character Sheet", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createCharacterAnalyzerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::CharacterAnalyzer, "Character Analyzer", Rect{x, y, 300.0f, 240.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::CharacterAnalyzer)
    );
    node->setContentText("Extracts facial traits, hair color, outfit style and pose");
    node->addInputPort("in_avatar", "Character Image", PortDataType::Image);
    node->addOutputPort("out_traits", "Character Traits", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createPoseCreatorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::PoseCreator, "Pose Creator", Rect{x, y, 300.0f, 260.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::PoseCreator)
    );
    node->setContentText("ControlNet OpenPose skeletal reference generator");
    node->addOutputPort("out_pose", "Pose Map", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createScriptGeneratorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::ScriptGenerator, "Script Generator", Rect{x, y, 320.0f, 240.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ScriptGenerator)
    );
    node->setContentText("Generates story script, scene descriptions and camera cues");
    node->addInputPort("in_idea", "Idea / Story Concept", PortDataType::Text);
    node->addOutputPort("out_script", "Script Text", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createScriptViewerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::ScriptViewer, "Script Viewer", Rect{x, y, 340.0f, 260.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ScriptViewer)
    );
    node->addInputPort("in_script", "Script Input", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createVideoEditorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::VideoEditor, "Video Editor", Rect{x, y, 340.0f, 260.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::VideoEditor)
    );
    node->addInputPort("in_clip_a", "Video A", PortDataType::Image);
    node->addInputPort("in_clip_b", "Video B", PortDataType::Image);
    node->addOutputPort("out_video", "Edited Video", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createThreeDGeneratorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::ThreeDGenerator, "3D Generation", Rect{x, y, 420.0f, 480.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ThreeDGenerator)
    );
    node->setContentText("Generate 3D Meshes (.glb) from multiview or image");
    node->setProperty("threed_mode", "multiview_to_3d");
    node->setProperty("threed_model_version", "v2.5-20250123");
    node->setProperty("threed_texture", "true");
    node->setProperty("threed_texture_quality", "standard");
    node->setProperty("threed_texture_alignment", "original_image");
    node->setProperty("threed_pbr", "true");
    node->setProperty("threed_quad_mesh", "false");
    node->setProperty("threed_face_limit", "0");
    node->setProperty("threed_status", "idle");
    node->setProperty("threed_tab", "preview3d");
    node->setProperty("threed_yaw", "25");
    node->setProperty("threed_pitch", "20");
    node->setProperty("threed_bg", "#1e293b");

    node->addInputPort("in_front", "Front View (Required)", PortDataType::Image);
    node->addInputPort("in_left", "Left View", PortDataType::Image);
    node->addInputPort("in_back", "Back View", PortDataType::Image);
    node->addInputPort("in_right", "Right View", PortDataType::Image);
    node->addInputPort("in_prompt", "Prompt / Instructions", PortDataType::Text);
    node->addOutputPort("out_mesh", "3D Model (.glb)", PortDataType::Model3D);
    node->addOutputPort("out_rendered", "Turntable Render", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createThreeDViewerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::ThreeDViewer, "3D Viewer", Rect{x, y, 420.0f, 480.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::ThreeDViewer)
    );
    node->setContentText("Inspect and render 3D GLB/glTF models in interactive viewport");
    node->setProperty("threed_bg", "#1e293b");
    node->setProperty("threed_auto_rotate", "true");
    node->setProperty("threed_wireframe", "false");
    node->setProperty("threed_rotation_speed", "30");
    node->setProperty("threed_exposure", "1.0");
    node->setProperty("threed_environment", "neutral");
    node->setProperty("threed_yaw", "30");
    node->setProperty("threed_pitch", "20");
    node->setProperty("threed_distance", "2.5");

    node->addInputPort("in_model", "3D Model (.glb)", PortDataType::Model3D);
    node->addInputPort("in_url", "Model URL / Path", PortDataType::Text);
    node->addOutputPort("out_model", "3D Model Relay", PortDataType::Model3D);
    node->addOutputPort("out_snapshot", "Viewport Snapshot", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createBatchPrepareNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::BatchPrepare, "Batch Prepare", Rect{x, y, 680.0f, 480.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::BatchPrepare)
    );
    node->addInputPort("in_image", "Source Image", PortDataType::Image);
    node->addInputPort("in_images", "Batch Images", PortDataType::Any);
    node->addOutputPort("out_front", "Front View", PortDataType::Image);
    node->addOutputPort("out_back", "Back View", PortDataType::Image);
    node->addOutputPort("out_left", "Left View", PortDataType::Image);
    node->addOutputPort("out_right", "Right View", PortDataType::Image);
    node->addOutputPort("out_image", "Primary Active View", PortDataType::Image);
    node->addOutputPort("out_images", "All Active Views", PortDataType::Image);
    node->addOutputPort("out_multiview", "Multiview", PortDataType::Any);
    node->addOutputPort("out_mesh", "3D Mesh", PortDataType::Model3D);
    node->addOutputPort("out_zip", "Packs ZIP", PortDataType::Flow);

    Core::Batch::BatchPrepareNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createDataReaderNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::DataReader, "Data Reader", Rect{x, y, 360.0f, 420.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::DataReader)
    );
    node->addInputPort("in_data", "Data Stream", PortDataType::Any);
    node->addOutputPort("out_data", "Data Stream", PortDataType::Text);
    node->addOutputPort("out_text", "Text Data", PortDataType::Text);
    node->addOutputPort("out_images", "Images", PortDataType::Image);

    Core::Text::DataReaderNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createDataProtectionNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id, NodeKind::DataProtection, "Data Protection / Lounge", Rect{x, y, 300.0f, 200.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::DataProtection)
    );
    node->setContentText("Session data protection, mini-games & relaxation lounge");
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createNoteNode(EntityId id, float x, float y, const std::string& noteText) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::Note,
        "Note",
        Rect{x, y, 340.0f, 360.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::Note)
    );
    node->addInputPort("in_prompt_data", "Sequence Prompts", PortDataType::Text);
    node->addOutputPort("out_note", "Note Text", PortDataType::Text);

    Core::Text::NoteNodeState state;
    state.text = noteText;
    state.saveToNode(*node);
    node->setContentText(noteText);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createRerouteDotNode(EntityId id, float x, float y, PortDataType dataType) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::RerouteDot,
        "•",
        Rect{x, y, 36.0f, 36.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::RerouteDot)
    );
    node->setHeaderHeight(36.0f);
    node->addInputPort("in", "", dataType);
    node->addOutputPort("out", "", dataType);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createPromptSanitizerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::PromptSanitizer,
        "Prompt Sanitizer",
        Rect{x, y, 300.0f, 220.0f},
        NodeEntity::getDefaultHeaderColor(NodeKind::PromptSanitizer)
    );
    node->addInputPort("in_prompt", "Source Prompt", PortDataType::Text);
    node->addOutputPort("out_sanitized", "Sanitized Prompt", PortDataType::Text);

    Core::Text::PromptSanitizerNodeState state;
    state.saveToNode(*node);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createComfyWorkflowNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(
        id,
        NodeKind::ComfyWorkflow,
        "ComfyUI Workflow",
        Rect{x, y, 340.0f, 280.0f},
        DirectX::XMFLOAT4{0.11f, 0.38f, 0.30f, 1.0f}
    );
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
