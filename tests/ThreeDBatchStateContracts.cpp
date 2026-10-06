#include "ImageContractSupport.h"

void ThreeDBatchStateContracts(QTemporaryDir &dir, QImage &image, const QString &path, QString &error) {
    // 7. R09 PortDataType::Model3D contract
    check(Canvas::NodePort::areDataTypesCompatible(Canvas::PortDataType::Model3D,
                                                   Canvas::PortDataType::Model3D),
          "Model3D <-> Model3D should be compatible");
    check(Canvas::NodePort::areDataTypesCompatible(Canvas::PortDataType::Model3D, Canvas::PortDataType::Any),
          "Model3D <-> Any should be compatible");
    check(Canvas::NodePort::areDataTypesCompatible(Canvas::PortDataType::Any, Canvas::PortDataType::Model3D),
          "Any <-> Model3D should be compatible");
    check(
        !Canvas::NodePort::areDataTypesCompatible(Canvas::PortDataType::Model3D, Canvas::PortDataType::Image),
        "Model3D <-> Image should NOT be compatible");

    // 8. R09 ThreeDGenerator Node Factory & Port Configuration
    auto gen3d = Canvas::NodeFactory::createThreeDGeneratorNode(101, 100.0f, 200.0f);
    check(gen3d != nullptr, "createThreeDGeneratorNode returned null");
    check(gen3d->getKind() == Canvas::NodeKind::ThreeDGenerator, "ThreeDGenerator kind mismatch");
    check(gen3d->getBounds().width == 420.0f && gen3d->getBounds().height == 480.0f,
          "ThreeDGenerator bounds mismatch");
    auto *meshPort = gen3d->findPort("out_mesh");
    check(meshPort != nullptr && meshPort->dataType == Canvas::PortDataType::Model3D,
          "out_mesh port must be Model3D");
    auto *renderPort = gen3d->findPort("out_rendered");
    check(renderPort != nullptr && renderPort->dataType == Canvas::PortDataType::Image,
          "out_rendered port must be Image");
    check(gen3d->findPort("in_front") != nullptr, "in_front port missing");
    check(gen3d->findPort("in_left") != nullptr, "in_left port missing");
    check(gen3d->findPort("in_back") != nullptr, "in_back port missing");
    check(gen3d->findPort("in_right") != nullptr, "in_right port missing");
    check(gen3d->getProperty("threed_mode") == "multiview_to_3d", "default mode must be multiview_to_3d");

    // 9. R09 ThreeDViewer Node Factory & Port Configuration
    auto view3d = Canvas::NodeFactory::createThreeDViewerNode(102, 300.0f, 400.0f);
    check(view3d != nullptr, "createThreeDViewerNode returned null");
    check(view3d->getKind() == Canvas::NodeKind::ThreeDViewer, "ThreeDViewer kind mismatch");
    check(view3d->getBounds().width == 420.0f && view3d->getBounds().height == 480.0f,
          "ThreeDViewer bounds mismatch");
    auto *inModelPort = view3d->findPort("in_model");
    check(inModelPort != nullptr && inModelPort->dataType == Canvas::PortDataType::Model3D,
          "in_model port must be Model3D");
    auto *outModelPort = view3d->findPort("out_model");
    check(outModelPort != nullptr && outModelPort->dataType == Canvas::PortDataType::Model3D,
          "out_model port must be Model3D");
    auto *outSnapshotPort = view3d->findPort("out_snapshot");
    check(outSnapshotPort != nullptr && outSnapshotPort->dataType == Canvas::PortDataType::Image,
          "out_snapshot port must be Image");

    // 10. R09 SceneSerializer serialization & deserialization round-trip
    Canvas::CanvasScene r09Scene;
    Canvas::CanvasCamera r09Camera;
    view3d->setProperty("threed_bg", "#000000");
    view3d->setProperty("threed_wireframe", "true");
    view3d->setProperty("threed_yaw", "45.0");
    r09Scene.addEntity(gen3d);
    r09Scene.addEntity(view3d);
    auto serializedR09 = Serialization::SceneSerializer::serializeToByteArray(r09Scene, r09Camera);
    Canvas::CanvasScene deserializedR09;
    Canvas::CanvasCamera deserializedCamera;
    check(Serialization::SceneSerializer::deserializeFromByteArray(serializedR09, deserializedR09,
                                                                   deserializedCamera),
          "R09 scene deserialization failed");
    auto restoredGen3d = std::dynamic_pointer_cast<Canvas::NodeEntity>(deserializedR09.getEntity(101));
    auto restoredView3d = std::dynamic_pointer_cast<Canvas::NodeEntity>(deserializedR09.getEntity(102));
    check(restoredGen3d != nullptr && restoredGen3d->getKind() == Canvas::NodeKind::ThreeDGenerator,
          "ThreeDGenerator not restored");
    check(restoredView3d != nullptr && restoredView3d->getKind() == Canvas::NodeKind::ThreeDViewer,
          "ThreeDViewer not restored");
    check(restoredView3d->getProperty("threed_bg") == "#000000", "ThreeDViewer threed_bg lost");
    check(restoredView3d->getProperty("threed_wireframe") == "true", "ThreeDViewer threed_wireframe lost");
    check(restoredView3d->findPort("in_model") != nullptr &&
              restoredView3d->findPort("in_model")->dataType == Canvas::PortDataType::Model3D,
          "restored in_model port is not Model3D");

    // 11. R10 BatchPrepare Node Factory & Port Configuration
    auto batchNode = Canvas::NodeFactory::createBatchPrepareNode(103, 50.0f, 60.0f);
    check(batchNode != nullptr, "createBatchPrepareNode returned null");
    check(batchNode->getKind() == Canvas::NodeKind::BatchPrepare, "BatchPrepare kind mismatch");
    check(batchNode->getBounds().width == 680.0f && batchNode->getBounds().height == 480.0f,
          "BatchPrepare bounds mismatch");
    check(batchNode->findPort("in_image") != nullptr &&
              batchNode->findPort("in_image")->dataType == Canvas::PortDataType::Image,
          "in_image must be Image");
    check(batchNode->findPort("in_images") != nullptr &&
              batchNode->findPort("in_images")->dataType == Canvas::PortDataType::Any,
          "in_images must be Any");
    check(batchNode->findPort("out_front") != nullptr &&
              batchNode->findPort("out_front")->dataType == Canvas::PortDataType::Image,
          "out_front must be Image");
    check(batchNode->findPort("out_back") != nullptr &&
              batchNode->findPort("out_back")->dataType == Canvas::PortDataType::Image,
          "out_back must be Image");
    check(batchNode->findPort("out_left") != nullptr &&
              batchNode->findPort("out_left")->dataType == Canvas::PortDataType::Image,
          "out_left must be Image");
    check(batchNode->findPort("out_right") != nullptr &&
              batchNode->findPort("out_right")->dataType == Canvas::PortDataType::Image,
          "out_right must be Image");
    check(batchNode->findPort("out_multiview") != nullptr &&
              batchNode->findPort("out_multiview")->dataType == Canvas::PortDataType::Any,
          "out_multiview must be Any");
    check(batchNode->findPort("out_mesh") != nullptr &&
              batchNode->findPort("out_mesh")->dataType == Canvas::PortDataType::Model3D,
          "out_mesh must be Model3D");
    check(batchNode->findPort("out_zip") != nullptr &&
              batchNode->findPort("out_zip")->dataType == Canvas::PortDataType::Flow,
          "out_zip must be Flow");

    // 12. R10 BatchPrepareNodeState Logic (presets, slicing, packs)
    Core::Batch::BatchPrepareNodeState bpState;
    bpState.assetBaseName = "HeroWarrior";
    bpState.gridConfig.applyPreset("2x2");
    check(bpState.gridConfig.cols == 2 && bpState.gridConfig.rows == 2, "2x2 preset failed");
    auto rects2x2 = bpState.computeSliceRects(1000, 1000);
    check(rects2x2.size() == 4, "2x2 slice rect count must be 4");

    bpState.gridConfig.applyPreset("1x4");
    check(bpState.gridConfig.cols == 4 && bpState.gridConfig.rows == 1, "1x4 preset failed");
    auto rects1x4 = bpState.computeSliceRects(1000, 250);
    check(rects1x4.size() == 4, "1x4 slice rect count must be 4");

    bpState.activeViews.front = "test_front.png";
    bpState.activeViews.back = "test_back.png";
    bpState.activeViews.left = "test_left.png";
    bpState.activeViews.right = "test_right.png";
    bpState.addPackFromActiveViews();
    check(bpState.packs.size() == 1, "pack creation failed");
    check(bpState.packs[0].name.startsWith("HeroWarrior"), "pack name should start with base name");
    check(bpState.packs[0].views.front == "test_front.png", "pack front view mismatch");

    bpState.duplicatePack(bpState.packs[0].id);
    check(bpState.packs.size() == 2, "pack duplicate failed");
    check(bpState.packs[1].name.contains("Copy"), "duplicated pack name missing Copy");

    bpState.invertPacksSelection();
    check(!bpState.packs[0].enabled && !bpState.packs[1].enabled, "invert selection failed");

    bpState.deletePack(bpState.packs[1].id);
    check(bpState.packs.size() == 1, "pack delete failed");

    bpState.saveToNode(*batchNode);
    auto loadedBpState = Core::Batch::BatchPrepareNodeState::fromNode(*batchNode);
    check(loadedBpState.assetBaseName == "HeroWarrior", "BatchPrepareNodeState assetBaseName lost");
    check(loadedBpState.packs.size() == 1, "BatchPrepareNodeState packs lost");
    check(loadedBpState.packs[0].views.front == "test_front.png", "restored pack views lost");

    // 13. R10 SceneSerializer round-trip & React BATCH_PREPARE import
    Canvas::CanvasScene r10Scene;
    Canvas::CanvasCamera r10Camera;
    r10Scene.addEntity(batchNode);
    auto serializedR10 = Serialization::SceneSerializer::serializeToByteArray(r10Scene, r10Camera);
    Canvas::CanvasScene deserializedR10;
    Canvas::CanvasCamera deserializedR10Cam;
    check(Serialization::SceneSerializer::deserializeFromByteArray(serializedR10, deserializedR10,
                                                                   deserializedR10Cam),
          "R10 scene deserialization failed");
    auto restoredBatchNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(deserializedR10.getEntity(103));
    check(restoredBatchNode != nullptr && restoredBatchNode->getKind() == Canvas::NodeKind::BatchPrepare,
          "BatchPrepare not restored");
    auto restoredState = Core::Batch::BatchPrepareNodeState::fromNode(*restoredBatchNode);
    check(restoredState.assetBaseName == "HeroWarrior" && restoredState.packs.size() == 1,
          "restored BatchPrepareNodeState corrupted");

    // React Canvas BATCH_PREPARE import
    QJsonObject reactBpDoc;
    QJsonArray reactBpNodes;
    QJsonObject reactBpNode;
    reactBpNode["id"] = "react-bp-1";
    reactBpNode["type"] = "BATCH_PREPARE";
    reactBpNode["title"] = "Batch Prepare React";
    QJsonObject rBpPos;
    rBpPos["x"] = 200.0;
    rBpPos["y"] = 300.0;
    reactBpNode["position"] = rBpPos;
    reactBpNode["width"] = 680.0;
    reactBpNode["height"] = 480.0;
    reactBpNode["value"] = QString::fromUtf8(QJsonDocument(bpState.toJson()).toJson(QJsonDocument::Compact));
    reactBpNodes.append(reactBpNode);
    reactBpDoc["nodes"] = reactBpNodes;
    reactBpDoc["connections"] = QJsonArray{};

    Canvas::CanvasScene importedBpScene;
    Canvas::CanvasCamera importedBpCam;
    check(Serialization::SceneSerializer::importReactCanvas(reactBpDoc, importedBpScene, importedBpCam),
          "React BATCH_PREPARE import failed");
    check(importedBpScene.getAllEntities().size() == 1, "Imported entity count mismatch");
    auto impBpNode =
        std::dynamic_pointer_cast<Canvas::NodeEntity>(importedBpScene.getAllEntities().begin()->second);
    check(impBpNode != nullptr && impBpNode->getKind() == Canvas::NodeKind::BatchPrepare,
          "Imported node is not BatchPrepare");
    auto impState = Core::Batch::BatchPrepareNodeState::fromNode(*impBpNode);
    check(impState.assetBaseName == "HeroWarrior", "Imported BatchPrepareNodeState assetBaseName lost");
}
