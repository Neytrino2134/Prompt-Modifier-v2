#include "ImageContractSupport.h"

void ImageInputTransformContracts(QTemporaryDir &dir, QImage &image, const QString &path, QString &error) {
    // Fifty originals remain references through preparation, typed relay and editor planning.
    QStringList originals;
    std::vector<std::string> batchPaths;
    QImage referenceImage(32, 24, QImage::Format_RGB32);
    for (int index = 0; index < 50; ++index) {
        referenceImage.fill(QColor(index * 5, 70, 120));
        const auto originalPath = dir.filePath(QString("reference;%1.png").arg(index));
        check(referenceImage.save(originalPath), "Cannot save reference batch fixture");
        originals << originalPath;
        batchPaths.push_back(originalPath.toStdString());
    }
    auto references = Canvas::NodeFactory::createImageInputNode(900, 0, 0);
    references->setImageInputMode(4);
    references->setBatchSubMode(0);
    references->setBatchFiles(batchPaths);
    references->setCropBounds(0, 0, 1, 1);
    references->setIncludeOriginal(false);
    const auto unusedRoot = dir.filePath("reference-only-assets");
    const auto preparedReferences = Services::ImageInputService::prepare(*references, unusedRoot);
    check(preparedReferences.error.isEmpty() && preparedReferences.frames.size() == 50 &&
              preparedReferences.decodedSources == 0 && !QDir(unusedRoot).exists(),
          "Reference-only batch decoded pixels or created redundant artifacts");
    QStringList routedPaths;
    for (const auto &frame : preparedReferences.frames)
        routedPaths << frame.path;
    const auto relay = Services::PortValue::images(routedPaths);
    check(relay.isImages() && relay.imagePaths() == originals,
          "Typed relay altered the 50 original references or their ordering");
    auto referenceEditor = Canvas::NodeFactory::createImageEditorNode(901, 0, 0);
    referenceEditor->setSequenceMode(true);
    referenceEditor->setSequenceFrameCount(50);
    referenceEditor->setEditorRangeStart(1);
    referenceEditor->setEditorRangeEnd(50);
    referenceEditor->setContentText("Preserve original detail");
    Services::EditorInputs referenceInputs;
    referenceInputs.imagesA = relay.imagePaths();
    const auto referencePlan =
        Services::ImageEditorPlan::build(*referenceEditor, referenceInputs, "references");
    check(referencePlan.error.isEmpty() && referencePlan.frames.size() == 50,
          "Editor failed to plan 50 referenced original frames");
    for (int index = 0; index < 50; ++index)
        check(referencePlan.frames[index].request.images == QStringList{originals[index]},
              "Editor frame planning substituted a thumbnail or wrong original");
    references->setImageInputMode(0);
    const auto plainBatch = Services::ImageInputService::prepare(*references, unusedRoot);
    check(plainBatch.frames.size() == 50 && plainBatch.decodedSources == 0,
          "Original mode dropped batch references");
    references->setImageInputMode(1);
    references->setCropBounds(0, 0, .5f, 1);
    const auto croppedBatch =
        Services::ImageInputService::prepare(*references, dir.filePath("crop-template"));
    check(croppedBatch.error.isEmpty() && croppedBatch.frames.size() == 50 &&
              croppedBatch.decodedSources == 50,
          "Single Crop failed to apply one template to the whole collection");
    for (const auto &frame : croppedBatch.frames)
        check(QImage(frame.path).size() == QSize(16, 24), "Collection crop used preview dimensions");
    references->setIncludeOriginal(true);
    const auto croppedWithSources =
        Services::ImageInputService::prepare(*references, dir.filePath("crop-with-sources"));
    check(croppedWithSources.error.isEmpty() && croppedWithSources.frames.size() == 100 &&
              croppedWithSources.frames.front().path == originals.front() &&
              QImage(croppedWithSources.frames[1].path).size() == QSize(16, 24),
          "Single Crop output option did not include each original before its processed result");
    references->setIncludeOriginal(false);
    references->setImageInputMode(3);
    references->setImagePathA(originals[17].toStdString());
    references->setGridRows(1);
    references->setGridCols(2);
    references->setCropBounds(0, 0, 1, 1);
    const auto selectedGrid =
        Services::ImageInputService::prepare(*references, dir.filePath("selected-grid"));
    check(selectedGrid.frames.size() == 2 && selectedGrid.decodedSources == 1,
          "Grid processed the collection instead of the selected source");
    references->clearBatchFiles();
    references->setImageInputMode(0);
    references->setImagePathA(originals.first().toStdString());
    const auto singleReference = Services::ImageInputService::prepare(*references, unusedRoot);
    check(singleReference.error.isEmpty() && singleReference.decodedSources == 0 &&
              singleReference.frames.first().path == originals.first(),
          "Single-image passthrough decoded or copied original pixels");
    references->setImagePathA(dir.filePath("absent.png").toStdString());
    check(!Services::ImageInputService::prepare(*references, unusedRoot).error.isEmpty(),
          "Reference validation accepted an absent source");

    // R08: per-file batch transforms, apply/reset, divider geometry and durable output identities.
    QImage batchFixture(120, 80, QImage::Format_RGB32);
    batchFixture.fill(Qt::red);
    const auto batchA = dir.path() + "/batchA.png", batchB = dir.path() + "/batchB.png";
    batchFixture.save(batchA);
    batchFixture.fill(Qt::blue);
    batchFixture.save(batchB);
    auto batchInput = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput, 79, 0, 0);
    batchInput->setBatchFiles({batchA.toStdString(), batchB.toStdString()});
    batchInput->setImageInputMode(4);
    batchInput->setBatchSubMode(1);
    batchInput->setIndividualGridSettings(true);
    batchInput->setIncludeOriginal(false);
    batchInput->setSelectedBatchIndex(0);
    batchInput->setGridRows(1);
    batchInput->setGridCols(1);
    batchInput->setCropBounds(0, 0, 0.5f, 1);
    batchInput->setSelectedBatchIndex(1);
    batchInput->setGridRows(1);
    batchInput->setGridCols(2);
    batchInput->setCropBounds(0, 0, 1, 1);
    auto batchSlices = Services::ImageInputService::prepare(*batchInput, dir.path() + "/owned-inputs");
    check(batchSlices.error.isEmpty() && batchSlices.frames.size() == 3,
          "Batch grid did not apply each file's settings");
    check(batchSlices.decodedSources == 2, "Actual transforms must decode each source exactly once");
    check(QImage(batchSlices.frames[0].path).size() == QSize(60, 80) &&
              QImage(batchSlices.frames[2].path).size() == QSize(60, 80),
          "Batch per-file crop dimensions lost");
    const auto retainedSlice = batchSlices.frames[0].path;
    batchInput->setSelectedBatchIndex(0);
    batchInput->applyCurrentGridToAll();
    batchSlices = Services::ImageInputService::prepare(*batchInput, dir.path() + "/owned-inputs");
    check(batchSlices.frames.size() == 2, "Apply current grid to all did not update actual transforms");
    batchInput->resetGridForAll();
    batchSlices = Services::ImageInputService::prepare(*batchInput, dir.path() + "/owned-inputs");
    check(batchSlices.frames.size() == 8 && QImage(retainedSlice).size() == QSize(60, 80),
          "Reset-all failed or subsequent run overwrote historical slice");
    batchInput->setImageInputMode(3);
    batchInput->setImagePathA(batchA.toStdString());
    batchInput->setGridRows(1);
    batchInput->setGridCols(2);
    batchInput->setCustomDividersEnabled(true);
    batchInput->setImageInputSetting("grid_col_dividers", "[0.25]");
    auto customSlices = Services::ImageInputService::prepare(*batchInput, dir.path() + "/owned-inputs");
    check(customSlices.frames.size() == 2 && QImage(customSlices.frames[0].path).width() == 30 &&
              QImage(customSlices.frames[1].path).width() == 90,
          "Custom divider ignored by actual slicing");
    batchInput->setBorderThicknessEnabled(true);
    batchInput->setImageInputSetting("grid_border_width", "4");
    auto borderSlices = Services::ImageInputService::prepare(*batchInput, dir.path() + "/owned-inputs");
    check(QImage(borderSlices.frames[0].path).width() == 28 &&
              QImage(borderSlices.frames[1].path).width() == 88,
          "Grid gutters not applied to outputs");
    batchInput->setImagePathA(dir.path().toStdString() + "/missing.png");
    check(!Services::ImageInputService::prepare(*batchInput, dir.path() + "/owned-inputs").error.isEmpty(),
          "Missing batch source silently omitted");

    batchInput->setImagePathA(batchA.toStdString());
    batchInput->setImageInputMode(4);
    batchInput->setSelectedBatchIndex(1);
    Canvas::CanvasScene batchDocument;
    batchDocument.addEntity(batchInput);
    batchDocument.select(batchInput->getId());
    const auto copiedBatch = Serialization::SceneSerializer::serializeSelected(batchDocument);
    Canvas::CanvasScene pastedBatchScene;
    const auto pastedBatch =
        Serialization::SceneSerializer::pasteFromByteArray(copiedBatch, pastedBatchScene);
    check(pastedBatch.size() == 1, "Batch clipboard paste failed");
    auto pastedInput = std::dynamic_pointer_cast<Canvas::NodeEntity>(pastedBatch.front());
    check(pastedInput && pastedInput->getBatchFiles() == batchInput->getBatchFiles() &&
              pastedInput->getSelectedBatchIndex() == 1 &&
              pastedInput->getProperty("batch_file_settings") ==
                  batchInput->getProperty("batch_file_settings"),
          "Clipboard dropped batch files, selection or per-file settings");
    Canvas::CanvasScene reopenedBatch;
    Canvas::CanvasCamera batchCamera;
    check(Serialization::SceneSerializer::deserializeFromByteArray(
              Serialization::SceneSerializer::serializeToByteArray(batchDocument, batchCamera), reopenedBatch,
              batchCamera),
          "Batch document round trip failed");
    auto reopenedInput = std::dynamic_pointer_cast<Canvas::NodeEntity>(reopenedBatch.getEntity(79));
    check(reopenedInput && reopenedInput->getBatchFiles().size() == 2 &&
              reopenedInput->getSelectedBatchIndex() == 1,
          "Native document lost batch sources/selection");
    Canvas::CanvasScene workerScene;
    auto workerInput = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput, 80, 0, 0);
    workerInput->setImagePathA(batchA.toStdString());
    workerScene.addEntity(workerInput);
    bool workerFinished = false, workerOK = true;
    Services::GraphExecutionEngine::instance().executeGraph(
        workerScene,
        [&](bool ok, const QString &) {
            workerFinished = true;
            workerOK = ok;
        },
        "input-worker", 80);
    check(!workerFinished,
          "Local image transform blocked the graph caller instead of dispatching background work");
    workerScene.removeEntity(80);
    auto workerReplacement = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput, 80, 0, 0);
    workerScene.addEntity(workerReplacement);
    QElapsedTimer workerWait;
    workerWait.start();
    while (!workerFinished && workerWait.elapsed() < 3000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    check(workerFinished && !workerOK && workerReplacement->getGeneratedSlicePaths().empty(),
          "Background slice result leaked into a replacement node");
}
