#include "NodeFactory.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include "core/batch/BatchPrepareNodeState.h"
#include <filesystem>

namespace Canvas {

std::shared_ptr<NodeEntity> NodeFactory::createCharacterCardNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::CharacterCard, "Character Card",
                                             Rect{x, y, 320.0f, 260.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::CharacterCard));
    node->setContentText("A charismatic protagonist with cybernetic implants");
    node->setProperty("name", "Cyber Hero");
    node->addInputPort("in_avatar", "Avatar Image", PortDataType::Image);
    node->addInputPort("in_style", "Style Reference", PortDataType::Text);
    node->addOutputPort("out_prompt", "Character Prompt", PortDataType::Text);
    node->addOutputPort("out_avatar", "Avatar", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createCharacterGeneratorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::CharacterGenerator, "Character Generator",
                                             Rect{x, y, 340.0f, 280.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::CharacterGenerator));
    node->setContentText("Generate consistent character sheets with multiple viewpoints");
    node->addInputPort("in_concept", "Concept", PortDataType::Text);
    node->addOutputPort("out_sheet", "Character Sheet", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createCharacterAnalyzerNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::CharacterAnalyzer, "Character Analyzer",
                                             Rect{x, y, 300.0f, 240.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::CharacterAnalyzer));
    node->setContentText("Extracts facial traits, hair color, outfit style and pose");
    node->addInputPort("in_avatar", "Character Image", PortDataType::Image);
    node->addOutputPort("out_traits", "Character Traits", PortDataType::Text);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createPoseCreatorNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::PoseCreator, "Pose Creator", Rect{x, y, 300.0f, 260.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::PoseCreator));
    node->setContentText("ControlNet OpenPose skeletal reference generator");
    node->addOutputPort("out_pose", "Pose Map", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createThreeDGeneratorNode(EntityId id, float x, float y) {
    auto node = std::make_shared<NodeEntity>(id, NodeKind::ThreeDGenerator, "3D Generation",
                                             Rect{x, y, 460.0f, 680.0f},
                                             NodeEntity::getDefaultHeaderColor(NodeKind::ThreeDGenerator));
    node->setContentText("Generate 3D Meshes (.glb) from multiview or image");
    node->setProperty("threed_mode", "multiview_to_3d");
    node->setProperty("threed_model_version", "v3.1-20260211");
    node->setProperty("threed_texture", "true");
    node->setProperty("threed_texture_quality", "standard");
    node->setProperty("threed_texture_alignment", "original_image");
    node->setProperty("threed_pbr", "true");
    node->setProperty("threed_auto_save", "true");
    node->setProperty("threed_quad_mesh", "false");
    node->setProperty("threed_face_limit", "0");
    node->setProperty("threed_status", "idle");
    node->setProperty("threed_tab", "preview3d");
    node->setProperty("threed_yaw", "0");
    node->setProperty("threed_pitch", "20");
    node->setProperty("threed_bg", "#383a3e");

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
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::ThreeDViewer, "3D Viewer", Rect{x, y, 420.0f, 480.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::ThreeDViewer));
    node->setContentText("Inspect 3D GLB models in an interactive viewport");
    node->setProperty("threed_bg", "#383a3e");
    node->setProperty("threed_auto_rotate", "false");
    node->setProperty("threed_wireframe", "false");
    node->setProperty("threed_rotation_speed", "30");
    node->setProperty("threed_exposure", "1.0");
    node->setProperty("threed_environment", "neutral");
    node->setProperty("threed_yaw", "0");
    node->setProperty("threed_pitch", "20");
    node->setProperty("threed_distance", "2.5");

    node->addInputPort("in_model", "3D Model (.glb)", PortDataType::Model3D);
    node->addInputPort("in_url", "Model URL / Path", PortDataType::Text);
    node->addOutputPort("out_model", "3D Model Relay", PortDataType::Model3D);
    node->addOutputPort("out_snapshot", "Viewport Snapshot", PortDataType::Image);
    return node;
}

std::shared_ptr<NodeEntity> NodeFactory::createBatchPrepareNode(EntityId id, float x, float y) {
    auto node =
        std::make_shared<NodeEntity>(id, NodeKind::BatchPrepare, "Batch Prepare", Rect{x, y, 680.0f, 480.0f},
                                     NodeEntity::getDefaultHeaderColor(NodeKind::BatchPrepare));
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

} // namespace Canvas
