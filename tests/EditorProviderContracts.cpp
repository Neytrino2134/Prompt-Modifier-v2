#include "ImageContractSupport.h"

void EditorProviderContracts(QTemporaryDir &dir, QImage &image, const QString &path, QString &error, Services::ImageExecutionService &imageService, Services::ImageRequest &capturedComfy, Services::ImageExecutionService::ResultDone &pendingComfyResult, const QString &semicolonPath) {
    // Milestone R07: AI ImageEditor provider selection & parity contracts
    auto editorR07 = Canvas::NodeFactory::createImageEditorNode(77, 1200.0f, 1200.0f);
    editorR07->setContentText("Futuristic cyberpunk city skyline");
    editorR07->setEditorInputImages({path.toStdString()});
    editorR07->setEditorInputImagesB({"ref_b.png"});

    // 1. Provider routing in plan
    editorR07->setProperty("provider", "comfy-local");
    auto missingWorkflowPlan = Services::ImageEditorPlan::build(*editorR07, {}, "test_doc");
    check(!missingWorkflowPlan.error.isEmpty() && missingWorkflowPlan.frames.isEmpty(),
          "Unconfigured Comfy editor admitted to queue");
    editorR07->setProperty(
        "comfy_workflow_json",
        R"({"1":{"class_type":"LoadImage","inputs":{"image":"a.png"}},"2":{"class_type":"LoadImage","inputs":{"image":"b.png"}},"3":{"class_type":"CLIPTextEncode","inputs":{"text":"Original"}},"9":{"class_type":"PreviewImage","inputs":{"images":["1",0]}}})");
    editorR07->setProperty("comfy_image_bindings",
                           R"({"a":{"nodeId":"1","input":"image"},"b":{"nodeId":"2","input":"image"}})");
    editorR07->setProperty("comfy_prompt_binding_node", "3");
    editorR07->setProperty("comfy_prompt_binding_input", "text");
    editorR07->setProperty("comfy_server_url", "http://127.0.0.1:9191/proxy");
    auto comfyPlan = Services::ImageEditorPlan::build(*editorR07, {}, "test_doc");
    check(comfyPlan.error.isEmpty(), "Comfy plan failed to build");
    check(comfyPlan.frames.first().request.provider == "comfy-local",
          "ImageEditorPlan did not propagate comfy-local provider");
    const auto &prepared = comfyPlan.frames.first().request;
    check(prepared.providerOptions["workflow"].toObject().size() == 4 &&
              prepared.providerOptions["outputNodes"].toArray().contains("9"),
          "Editor omitted workflow/output selection");
    check(prepared.imageRoles["a"] == QStringList{path} &&
              prepared.imageRoles["b"] == QStringList{"ref_b.png"},
          "Editor flattened A/B roles");
    check(prepared.providerOptions["serverUrl"].toString() == "http://127.0.0.1:9191/proxy/" &&
              prepared.providerOptions["promptBinding"].toObject()["nodeId"] == "3",
          "Editor omitted endpoint/prompt binding");
    editorR07->setProperty("comfy_image_bindings",
                           R"({"a":{"nodeId":"1","input":"image"},"b":{"nodeId":"1","input":"image"}})");
    check(!Services::ImageEditorPlan::build(*editorR07, {}, "test_doc").error.isEmpty(),
          "Colliding A/B bindings accepted");
    editorR07->setProperty("comfy_image_bindings",
                           R"({"a":{"nodeId":"1","input":"image"},"b":{"nodeId":"2","input":"image"}})");
    editorR07->setBatchApiMode(true);
    check(!Services::ImageEditorPlan::build(*editorR07, {}, "test_doc").error.isEmpty(),
          "Comfy admitted to Gemini Batch API");
    editorR07->setBatchApiMode(false);
    editorR07->setProperty("comfy_use_workflow_prompt", "true");
    editorR07->setContentText("");
    check(Services::ImageEditorPlan::build(*editorR07, {}, "test_doc").error.isEmpty(),
          "Workflow-owned prompt incorrectly requires editor text");
    editorR07->setContentText("Futuristic cyberpunk city skyline");
    UI::ComfyWorkflowModal editorSettings(editorR07);
    check(editorSettings.windowTitle().contains("Provider Settings"),
          "Image editor configured as independent workflow runner");
    QMetaObject::invokeMethod(&editorSettings, "onApplyAndClose", Qt::DirectConnection);
    check(editorR07->getEditorInputImagesB() == std::vector<std::string>{"ref_b.png"} &&
              editorR07->getContentText() == "Futuristic cyberpunk city skyline",
          "Provider settings overwrote node-owned input state");
    // Exercise the actual editor -> graph -> shared provider boundary, not just factory defaults.
    imageService.registerResultProvider("comfy-local", [&](const Services::ImageRequest &r,
                                                           Services::ImageExecutionService::ResultDone done) {
        capturedComfy = r;
        pendingComfyResult = done;
        return Services::GenerationQueue::Cancel{};
    });
    Canvas::CanvasScene editorComfyScene;
    editorComfyScene.addEntity(editorR07);
    bool editorComfyDone = false;
    Services::GraphExecutionEngine::instance().executeGraph(
        editorComfyScene,
        [&](bool ok, const QString &message) {
            if (!ok)
                throw std::runtime_error(message.toStdString());
            editorComfyDone = true;
        },
        "editor-comfy-test", 77);
    pendingComfyResult = {};
    for (int i = 0; i < 15; ++i)
        QCoreApplication::processEvents();
    check(bool(pendingComfyResult) && capturedComfy.providerOptions["workflow"].toObject().size() == 4 &&
              capturedComfy.imageRoles["b"] == QStringList{"ref_b.png"},
          "Native editor dispatch omitted executable Comfy configuration");
    Services::ImageResult editorResult;
    editorResult.paths = {path};
    pendingComfyResult(true, editorResult, {});
    check(editorComfyDone && !editorR07->isGenerating() &&
              editorR07->getEditorOutputImages().front() == path.toStdString(),
          "Comfy editor completion failed to project to node");
    auto galleryNode = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageViewer, 78, 0, 0);
    galleryNode->setGalleryIndex(100);
    galleryNode->setGallerySources({path.toStdString(), semicolonPath.toStdString()});
    check(galleryNode->getGalleryIndex() == 1, "Gallery retained invalid selection after source replacement");
    galleryNode->cycleGallery(-1001);
    check(galleryNode->getGalleryIndex() == 0, "Gallery negative navigation produced invalid index");
    galleryNode->setGallerySources({});
    check(galleryNode->getGallerySources().empty() && galleryNode->getImagePathA().empty(),
          "Cleared gallery resurrected previous image");

    editorR07->setProperty("provider", "gemini");
    auto geminiPlan = Services::ImageEditorPlan::build(*editorR07, {}, "test_doc");
    check(geminiPlan.frames.first().request.provider == "gemini",
          "ImageEditorPlan did not propagate gemini provider");

    // 2. Upstream sequence prompt sync test
    Services::EditorInputs seqInputs;
    Core::Sequence::PromptSequenceEditorNodeState upstreamSeq;
    upstreamSeq.addSourcePrompt(1, "Scene 1: Rainy alley");
    upstreamSeq.addSourcePrompt(2, "Scene 2: Neon bridge");
    Services::ImageEditorPlan::addPromptInput(seqInputs, QString::fromStdString(upstreamSeq.toJsonString()));
    check(seqInputs.framePrompts.size() == 2, "ImageEditorPlan failed to extract upstream sequence prompts");
    check(seqInputs.framePrompts[0] == "Scene 1: Rainy alley", "Synced frame prompt 0 mismatch");
    check(seqInputs.framePrompts[1] == "Scene 2: Neon bridge", "Synced frame prompt 1 mismatch");

    // 3. Note export contract for ImageEditor
    Core::Text::NoteNodeState noteExportState;
    noteExportState.text = "References from ImageEditor (Generated Outputs)";
    noteExportState.activeTab = "reference";
    Core::Text::NoteReferenceItem ref1;
    ref1.id = "out_ref_1";
    ref1.image = path.toStdString();
    ref1.caption = "Frame #1 Output";
    noteExportState.references.push_back(ref1);
    auto noteNodeR07 = Canvas::NodeFactory::createNoteNode(78, 1600.0f, 1200.0f);
    noteExportState.saveToNode(*noteNodeR07);
    auto parsedNoteExport = Core::Text::NoteNodeState::fromNode(*noteNodeR07);
    check(parsedNoteExport.references.size() == 1, "ImageEditor Note export references count mismatch");
    check(parsedNoteExport.references[0].caption == "Frame #1 Output",
          "ImageEditor Note export caption mismatch");

    // 4. R08 Frame subdivision contract
    auto framesNode = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput, 90, 0, 0);
    Canvas::NodeEntity::FrameItem fItem;
    fItem.rect = QRectF(0.0, 0.0, 1.0, 1.0);
    fItem.name = "sub_frame";
    fItem.cols = 2;
    fItem.rows = 3;
    framesNode->setFrameItems({fItem});
    auto subSlices = framesNode->computeFrameSliceRects();
    check(subSlices.size() == 6, "Frame subdivision failed to compute 2x3=6 subcells");
    check(subSlices[0].second == "sub_frame_r1c1", "Subcell naming mismatch");
    check(subSlices[5].second == "sub_frame_r3c2", "Subcell naming mismatch");
    check(std::abs(subSlices[0].first.width() - 0.5) < 1e-4 &&
              std::abs(subSlices[0].first.height() - 1.0 / 3.0) < 1e-4,
          "Subcell geometry mismatch");

    // 5. R08 Frame layout and aspect presets
    framesNode->applyFramesPresetLayout(2, 2);
    check(framesNode->getFrameItems().size() == 4, "applyFramesPresetLayout 2x2 failed");
    check(framesNode->getSelectedFrameIndex() == 0, "preset layout did not reset selection to 0");
    framesNode->applyAspectToSelectedFrame("16:9");
    auto itemsAfterAspect = framesNode->getFrameItems();
    check(std::abs(itemsAfterAspect[0].rect.height() - (itemsAfterAspect[0].rect.width() * 9.0 / 16.0)) <
              1e-4,
          "applyAspectToSelectedFrame 16:9 mismatch");

    // 6. R08 Grid selectedCells filtering
    auto gridNode = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput, 91, 0, 0);
    gridNode->setImageInputMode(3);
    gridNode->setGridRows(2);
    gridNode->setGridCols(2);
    auto allGridSlices = gridNode->computeGridSliceRects();
    check(allGridSlices.size() == 4, "Unfiltered grid should produce 4 slices");

    // Select only cells #0 and #3
    gridNode->setSelectedGridCells({0, 3});
    check(gridNode->isGridCellSelected(0) && !gridNode->isGridCellSelected(1) &&
              gridNode->isGridCellSelected(3),
          "isGridCellSelected mismatch");
    auto filteredGridSlices = gridNode->computeGridSliceRects();
    check(filteredGridSlices.size() == 2, "computeGridSliceRects failed to filter by selectedCells");
    check(filteredGridSlices[0].second == "r1c1" && filteredGridSlices[1].second == "r2c2",
          "Filtered slice names mismatch");

    // Toggle cell selection
    gridNode->toggleGridCellSelected(1);
    check(gridNode->isGridCellSelected(1), "toggleGridCellSelected failed to enable cell 1");
    gridNode->clearSelectedGridCells();
    check(gridNode->computeGridSliceRects().size() == 4,
          "clearSelectedGridCells failed to restore all 4 cells");
}
