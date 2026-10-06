#include "ImageContractSupport.h"

void CacheClipboardContracts(QTemporaryDir &dir, QImage &image, const QString &path, QString &error) {
    // 14. R11 ThumbnailCache bounded cleanup test
    {
        QTemporaryDir thumbDir;
        Services::ThumbnailCache cache(thumbDir.path().toStdString());
        QImage testImg(64, 64, QImage::Format_RGB32);
        testImg.fill(Qt::yellow);
        QString sourceImgPath = dir.path() + "/cache_source.png";
        check(testImg.save(sourceImgPath, "PNG"), "source save failed");

        check(cache.saveThumbnail(sourceImgPath.toStdString(), 64, testImg), "thumbnail save failed");
        QImage readBack;
        check(cache.getThumbnail(sourceImgPath.toStdString(), 64, readBack), "thumbnail readback failed");

        // Verify cleanOldCache removes cache files without touching original source
        cache.cleanOldCache(0, 0); // 0 max days and 0 max bytes forces eviction
        check(QFile::exists(sourceImgPath), "original source image was deleted by thumbnail cache cleanup!");
    }

    // 15. R11 SceneSerializer serializeSelected & pasteFromByteArray round-trip for 3D/Batch nodes
    {
        Canvas::CanvasScene copyScene;
        auto bpOrig = Canvas::NodeFactory::createBatchPrepareNode(201, 100.0f, 100.0f);
        bpOrig->setProperty("test_key", "custom_value");
        Core::Batch::BatchPrepareNodeState s;
        s.assetBaseName = "PastedHero";
        s.activeViews.front = path;
        s.addPackFromActiveViews();
        s.packs.back().status = "success";
        s.packs.back().modelUrl = "cube";
        s.saveToNode(*bpOrig);

        auto tvOrig = Canvas::NodeFactory::createThreeDViewerNode(202, 800.0f, 100.0f);
        tvOrig->setProperty("threed_bg", "#374151");

        auto tgOrig = Canvas::NodeFactory::createThreeDGeneratorNode(203, 1200, 100);
        tgOrig->setProperty("threed_face_limit", "12000");
        copyScene.addEntity(tgOrig);
        copyScene.addEntity(bpOrig);
        copyScene.addEntity(tvOrig);
        copyScene.select(201, false);
        copyScene.select(202, false);
        copyScene.select(203, false);
        copyScene.addConnection(201, "out_mesh", 202, "in_model", Canvas::PortDataType::Model3D);

        auto clipData = Serialization::SceneSerializer::serializeSelected(copyScene);
        check(!clipData.isEmpty(), "serializeSelected returned empty");

        Canvas::CanvasScene targetScene;
        auto pastedEntities =
            Serialization::SceneSerializer::pasteFromByteArray(clipData, targetScene, 40.0f, 40.0f);
        check(pastedEntities.size() == 3, "pasted entity count mismatch");

        std::shared_ptr<Canvas::NodeEntity> pastedBp, pastedTv, pastedTg;
        for (const auto &ent : pastedEntities) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (node && node->getKind() == Canvas::NodeKind::BatchPrepare)
                pastedBp = node;
            if (node && node->getKind() == Canvas::NodeKind::ThreeDViewer)
                pastedTv = node;
            if (node && node->getKind() == Canvas::NodeKind::ThreeDGenerator)
                pastedTg = node;
        }
        check(pastedBp != nullptr, "pasted BatchPrepare missing");
        check(pastedTv != nullptr, "pasted ThreeDViewer missing");
        check(pastedTg && pastedTg->getId() != 203 && pastedTg->getProperty("threed_face_limit") == "12000",
              "ThreeDGenerator clipboard properties or fresh ID lost");
        check(targetScene.getAllConnections().size() == 1, "clipboard model connection lost");
        check(pastedBp->getId() != 201, "pasted entity must receive a fresh ID");
        check(pastedTv->getId() != 202, "pasted entity must receive a fresh ID");
        check(pastedBp->getProperty("test_key") == "custom_value", "custom property lost in copy/paste");
        auto restoredBpState = Core::Batch::BatchPrepareNodeState::fromNode(*pastedBp);
        check(restoredBpState.assetBaseName == "PastedHero" && restoredBpState.packs.size() == 1 &&
                  restoredBpState.packs[0].views.front == path && restoredBpState.packs[0].modelUrl == "cube",
              "BatchPrepareNodeState lost in copy/paste");
        check(pastedTv->getProperty("threed_bg") == "#374151", "ThreeDViewer threed_bg lost in copy/paste");
    }

    {
        Core::Batch::BatchPrepareNodeState state;
        state.gridConfig.cols = 2;
        state.gridConfig.rows = 1;
        state.gridConfig.enableBorder = false;
        state.gridConfig.colDividers = {0.25f};
        auto rects = state.computeSliceRects(100, 100);
        check(rects[0].width() == 25 && rects[1].x() == 25, "custom divider ignored");
        const auto sliceSource = dir.filePath("immutable-source.png");
        QImage sliceFixture(100, 100, QImage::Format_RGB32);
        sliceFixture.fill(Qt::blue);
        check(sliceFixture.save(sliceSource), "slice fixture write");
        const auto first = state.sliceImage(sliceSource, dir.filePath("slices"));
        state.gridConfig.colDividers = {0.75f};
        const auto second = state.sliceImage(sliceSource, dir.filePath("slices"));
        check(first.size() == 2 && second.size() == 2 && first[0] != second[0],
              "slices overwrite saved pack assets");
        check(QImage(first[0]).width() == 25 && QImage(second[0]).width() == 75,
              "old slice changed after re-slice");
        QTemporaryDir cacheDir;
        Services::ThumbnailCache cache(cacheDir.path().toStdString());
        cache.saveThumbnail(path.toStdString(), 60, image);
        const auto thumb = QString::fromStdString(cache.getCacheFilePath(path.toStdString(), 60));
        QFile unrelated(cacheDir.filePath("user-original.png"));
        check(unrelated.open(QIODevice::WriteOnly), "foreign cache file");
        unrelated.write("original");
        unrelated.close();
        cache.cleanOldCache(7, 1);
        check(!QFile::exists(thumb) && QFile::exists(unrelated.fileName()) && QFile::exists(path),
              "quota or cache ownership violation");
        Canvas::CanvasScene scene;
        auto batch = Canvas::NodeFactory::createBatchPrepareNode(401, 0, 0);
        auto viewer = Canvas::NodeFactory::createImageViewerNode(402, 0, 0);
        state.activeViews.front = path;
        state.saveToNode(*batch);
        scene.addEntity(batch);
        scene.addEntity(viewer);
        scene.addConnection(401, "out_front", 402, "in_image", Canvas::PortDataType::Image);
        bool done = false, ok = false;
        Services::GraphExecutionEngine::instance().executeGraph(scene, [&](bool success, const QString &) {
            done = true;
            ok = success;
        });
        check(done && ok && viewer->getImagePathA() == path.toStdString(),
              "BatchPrepare named image output not executable");
        auto changed = state;
        changed.activeViews.front = first[0];
        changed.addPackFromActiveViews();
        changed.packs.back().status = "success";
        changed.packs.back().modelUrl = "cube";
        changed.saveToNode(*batch);
        auto edited = changed;
        edited.activeViews.front = second[0];
        Commands::BatchPrepareSettingsCommand editPack(batch, edited);
        editPack.execute();
        auto editedState = Core::Batch::BatchPrepareNodeState::fromNode(*batch);
        check(editedState.packs.back().views.front == second[0] &&
                  editedState.packs.back().status == "queued" && editedState.packs.back().modelUrl.isEmpty(),
              "active pack view change retained stale 3D result");
        editPack.undo();
        check(Core::Batch::BatchPrepareNodeState::fromNode(*batch).activeViews.front == first[0],
              "batch settings undo lost original view");
        state.addPackFromActiveViews();
        state.packs.back().modelUrl = "cube";
        state.packs.back().status = "success";
        state.saveToNode(*batch);
        auto modelViewer = Canvas::NodeFactory::createThreeDViewerNode(404, 0, 0);
        scene.addEntity(modelViewer);
        scene.addConnection(401, "out_mesh", 404, "in_model", Canvas::PortDataType::Model3D);
        done = false;
        ok = false;
        Services::GraphExecutionEngine::instance().executeGraph(scene, [&](bool success, const QString &) {
            done = true;
            ok = success;
        });
        check(done && ok && modelViewer->getProperty("threed_model_url") == "cube",
              "BatchPrepare mesh to ThreeDViewer contract failed");

        state.activeViews.back = first[0];
        state.activeViews.left = second[0];
        state.mutedViews.front = true;
        state.saveToNode(*batch);
        auto collectionViewer = Canvas::NodeFactory::createImageViewerNode(405, 0, 0);
        scene.addEntity(collectionViewer);
        scene.addConnection(401, "out_images", 405, "in_image", Canvas::PortDataType::Image);
        done = false;
        ok = false;
        Services::GraphExecutionEngine::instance().executeGraph(scene, [&](bool success, const QString &) {
            done = true;
            ok = success;
        });
        check(done && ok && collectionViewer->getGeneratedSlicePaths().size() == 2 &&
                  collectionViewer->getImagePathA() == first[0].toStdString(),
              "BatchPrepare active image collection reduced to one view");
        Services::ImageRequest recipe;
        recipe.prompt = "restore";
        recipe.model = "test-model";
        recipe.provider = "comfy-local";
        recipe.imageRoles["a"] = {path};
        recipe.aspectRatio = "16:9";
        recipe.providerOptions = {{"serverUrl", "http://localhost:8188"},
                                  {"workflow", QJsonObject{{"1", QJsonObject{{"class_type", "SaveImage"}}}}},
                                  {"outputNodes", QJsonArray{"1"}}};
        auto editor = Canvas::NodeFactory::createImageEditorNode(403, 0, 0);
        Services::restoreImageRecipe(*editor, recipe.recipe());
        check(editor->getModel() == "test-model" && editor->getProperty("provider") == "comfy-local" &&
                  editor->getAspectRatio() == "16:9" && editor->getProperty("comfy_output_nodes") == "1",
              "history recipe settings lost");
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        const auto inlineImage = "data:image/png;base64," + QString::fromLatin1(buffer.data().toBase64());
        state.inputImages = {inlineImage};
        state.activeViews.front = inlineImage;
        state.addPackFromActiveViews();
        const QJsonObject react{
            {"nodes", QJsonArray{QJsonObject{
                          {"id", "batch"},
                          {"type", "BATCH_PREPARE"},
                          {"position", QJsonObject{{"x", 0}, {"y", 0}}},
                          {"value", QString::fromUtf8(
                                        QJsonDocument(state.toJson()).toJson(QJsonDocument::Compact))}}}},
            {"connections", QJsonArray{}}};
        Canvas::CanvasScene imported;
        Canvas::CanvasCamera camera;
        check(Serialization::SceneSerializer::importReactCanvas(react, imported, camera),
              "inline React batch import");
        for (const auto &[id, entity] : imported.getAllEntities())
            if (auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity)) {
                const auto loaded = Core::Batch::BatchPrepareNodeState::fromNode(*n);
                check(QFile::exists(loaded.inputImages.first()) &&
                          QFile::exists(loaded.packs.back().views.front),
                      "React batch inline assets not materialized");
            }
    }
}
