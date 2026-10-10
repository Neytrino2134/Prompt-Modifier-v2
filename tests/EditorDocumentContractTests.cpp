// Scenario: AI Image Editor document and service contracts (scene round trip,
// asset/flag/transient persistence, frame planning with sparse indices, A/B
// combination, frame prompt priority, editor canvas paging, output image
// processing, per-frame masks, preview cache, scene lifetime, version
// invalidation, settings dialog/undo command, frame export).
#include "services/GeminiClient.h"
#include "services/ImageExecutionService.h"
#include "services/ImageEditorPlan.h"
#include "services/ImageProcessing.h"
#include "services/PreviewImageCache.h"
#include "services/FrameExport.h"
#include "serialization/SceneSerializer.h"
#include "canvas/NodeFactory.h"
#include "canvas/EditorCanvasPaging.h"
#include "app/ImageEditorSettingsDialog.h"
#include "commands/EditorSettingsCommand.h"
#include <QApplication>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QImage>
#include <QFile>
#include <QDir>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

int runEditorDocumentContracts(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        QTemporaryDir dir;
        QImage image(16, 12, QImage::Format_RGB32);
        image.fill(Qt::white);
        const auto path = dir.path() + "/image.png";
        check(image.save(path), "fixture write failed");
        QString error;

        Canvas::CanvasScene scene;
        Canvas::CanvasCamera camera;
        auto node = Canvas::NodeFactory::createImageEditorNode(900, 10, 20);
        node->setEditorInputImages({path.toStdString()});
        node->setEditorInputImagesB({path.toStdString()});
        node->setEditorOutputImages({"one.png", "two.png"});
        node->setBounds({10, 20, 1250, 810});
        node->setPinned(true);
        node->setBatchApiMode(true);
        node->setAutoDownload(true);
        node->setProperty("active_task_ids", "transient");
        node->setProperty("generation_token", "stable-origin");
        scene.addEntity(node);
        check(scene.generateId() > 900, "loaded ID collides with new node");
        auto lifetime = scene.lifetime();
        auto data = Serialization::SceneSerializer::serializeToByteArray(scene, camera);
        Canvas::CanvasScene loaded;
        Canvas::CanvasCamera loadedCamera;
        check(Serialization::SceneSerializer::deserializeFromByteArray(data, loaded, loadedCamera),
              "scene load failed");
        auto restored = std::dynamic_pointer_cast<Canvas::NodeEntity>(loaded.getEntity(900));
        check(restored && restored->getEditorOutputImages().size() == 2 &&
                  restored->getEditorInputImages().size() == 1,
              "editor assets lost");
        check(restored->getEditorInputImagesB().size() == 1, "source B references lost");
        check(restored->getBounds().width == 1250 && restored->isPinned() && restored->isBatchApiMode() &&
                  restored->isAutoDownload(),
              "editor flags or size lost");
        check(restored->getProperty("active_task_ids", "").empty() &&
                  restored->getProperty("generation_token", "") == "stable-origin",
              "transient tasks persisted or origin lost");

        auto editor = Canvas::NodeFactory::createImageEditorNode(1, 0, 0);
        editor->setContentText("Base");
        editor->setSequenceMode(true);
        editor->setSequenceFrameCount(3);
        editor->setEditorRangeEnd(3);
        editor->setEditorInputImages({"first", "second", "third"});
        editor->setEditorInputChecked(1, false);
        auto plan = Services::ImageEditorPlan::build(*editor, {}, "test");
        check(plan.error.isEmpty() && plan.frames.size() == 2 && plan.frames[1].index == 2 &&
                  plan.frames[1].request.images.first() == "third",
              "unchecked inputs compacted frame indices");

        editor->setSequentialCombinationMode(true);
        editor->setEditorInputImagesB({"reference"});
        plan = Services::ImageEditorPlan::build(*editor, {}, "test");
        check(plan.frames.first().request.images == QStringList({"first", "reference"}),
              "B combination lost");

        editor->setSequentialEditingWithPrompts(true);
        editor->setSequentialPromptMode(true);
        editor->setProperty("editor_frame_prompts", R"({"0":"Local"})");
        Services::EditorInputs inputs;
        Services::ImageEditorPlan::addPromptInput(
            inputs,
            R"({"sourcePrompts":[{"frameNumber":1,"prompt":"Source"}],"modifiedPrompts":[{"frameNumber":1,"prompt":"Modified"}]})");
        Services::ImageEditorPlan::addPromptInput(inputs, "Connected");
        plan = Services::ImageEditorPlan::build(*editor, inputs, "test");
        check(plan.frames.first().request.prompt == "Modified, Connected" &&
                  plan.frames.first().request.images == QStringList({"reference"}),
              "frame prompt priority or B-only editing failed");

        editor->setEditorInputImages({});
        editor->setSequentialEditingWithPrompts(false);
        editor->setSequentialCombinationMode(false);
        Services::EditorInputs sparse;
        sparse.imagesA = {"upstream-first", "", "upstream-third"};
        plan = Services::ImageEditorPlan::build(*editor, sparse, "test");
        check(plan.frames.size() == 2 && plan.frames[1].index == 2 &&
                  plan.frames[1].request.images.first() == "upstream-third",
              "upstream missing frame compacted indices");

        Services::EditorInputs literal;
        Services::ImageEditorPlan::addPromptInput(literal, "[1,2,3]");
        check(literal.text.size() == 1, "literal JSON text swallowed");

        const auto padded = Services::ImageProcessing::fitAspect(image, "1:1");
        check(padded.size() == QSize(16, 16) && padded.pixelColor(0, 0) == QColor(Qt::white),
              "aspect padding contract failed");
        QImage landscape(160, 100, QImage::Format_RGB32);
        landscape.fill(Qt::red);
        check(Services::ImageProcessing::cropLandscape169(landscape).size() == QSize(160, 90),
              "landscape crop incorrect");
        check(Services::ImageProcessing::cropLandscape169(padded).size() == padded.size(),
              "square image unexpectedly cropped");

        Services::ImageRequest savedRequest;
        savedRequest.prompt = "Metadata prompt";
        savedRequest.frame = 2;
        savedRequest.crop169 = true;
        const auto savedImage = dir.path() + "/result.png";
        check(Services::ImageProcessing::saveResult(landscape, savedRequest, savedImage, &error),
              "result save failed");
        QImage decoded(savedImage);
        check(decoded.size() == QSize(160, 90) && decoded.text("prompt") == "Metadata prompt" &&
                  decoded.text("frame") == "3",
              "output processing or PNG metadata lost");
        savedRequest.outputFormat = "jpeg";
        savedRequest.quality = "standard";
        const auto jpegResult = dir.path() + "/result.jpeg";
        check(Services::ImageProcessing::saveResult(landscape, savedRequest, jpegResult, &error),
              "JPEG result encoding failed");
        QFile jpegFile(jpegResult);
        jpegFile.open(QIODevice::ReadOnly);
        check(jpegFile.read(2) == QByteArray::fromHex("ffd8") && QImage(jpegResult).size() == QSize(160, 90),
              "JPEG selector produced PNG or wrong dimensions");
        savedRequest.outputFormat = "invalid";
        check(!Services::ImageProcessing::saveResult(landscape, savedRequest, dir.path() + "/invalid.bin",
                                                     &error) &&
                  !error.isEmpty(),
              "Unknown result format silently accepted");

        QImage mask(8, 8, QImage::Format_RGB32);
        mask.fill(Qt::white);
        const auto maskPath = dir.path() + "/mask.png";
        mask.save(maskPath);
        Services::ImageRequest masked;
        masked.prompt = "Edit";
        masked.images << path;
        masked.maskPath = maskPath;
        Services::GeminiClient::buildImagePayload(masked, &error);
        check(!error.isEmpty(), "mismatched mask accepted");

        editor->setSequenceFrameCount(64);
        editor->setEditorInputImages(std::vector<std::string>(25, "fixture"));
        Canvas::EditorCanvasPaging::turn(*editor, false, 1);
        check(Canvas::EditorCanvasPaging::index(*editor, false, 0) == 12, "input paging lost index");
        Canvas::EditorCanvasPaging::turn(*editor, true, 5);
        check(Canvas::EditorCanvasPaging::index(*editor, true, 3) == 63, "last output frame inaccessible");
        Canvas::EditorCanvasPaging::turn(*editor, true, 1);
        check(Canvas::EditorCanvasPaging::page(*editor, true) == 5, "output page exceeded limit");
        editor->setProperty("editor_source_bank", "B");
        check(Canvas::EditorCanvasPaging::page(*editor, false) == 0 &&
                  Canvas::EditorCanvasPaging::inputs(*editor).front() == "reference",
              "A/B pages or sources mixed");
        const Canvas::ImageEditorLayout layout(*editor);
        const double gridY = layout.contentY + 32;
        const double firstGapX=layout.leftX+(layout.leftW-12)/4+2;
        check(Canvas::EditorCanvasPaging::inputCell(*editor, {layout.leftX+1, gridY + 2}) == 0 &&
                  Canvas::EditorCanvasPaging::inputCell(*editor, {firstGapX, gridY + 2}) == -1,
              "input hit geometry disagrees with cell gap");

        editor->setProperty("editor_source_bank", "A");
        editor->setSequenceFrameCount(3);
        editor->setEditorRangeEnd(3);
        editor->setEditorInputImages({"first", "second", "third"});
        editor->setEditorInputChecked(1, true);
        editor->setProperty("editor_mask_source", "second");
        editor->setProperty("editor_mask_frame", "1");
        editor->setProperty("editor_mask_path", "mask.png");
        plan = Services::ImageEditorPlan::build(*editor, {}, "test");
        check(plan.frames.size() == 3 && plan.frames[0].request.maskPath.isEmpty() &&
                  plan.frames[1].request.maskPath == "mask.png" && plan.frames[2].request.maskPath.isEmpty(),
              "mask leaked to other frames");

        Services::PreviewImageCache previews;
        check(!previews.get(path, 100).isNull(), "preview decode failed");
        const auto reads = previews.decodeCount();
        previews.get(path, 100);
        check(previews.decodeCount() == reads, "repaint decoded the original again");
        QImage replacement(32, 24, QImage::Format_RGB32);
        replacement.fill(Qt::blue);
        replacement.save(path);
        check(previews.get(path, 100).size() == replacement.size() && previews.decodeCount() == reads + 1,
              "changed image reused stale preview");

        scene.clear();
        check(lifetime.expired(), "clear did not invalidate old graph execution");
        const auto saved = Serialization::SceneSerializer::serializeToByteArray(loaded, loadedCamera);
        check(!Serialization::SceneSerializer::deserializeFromByteArray("{\"version\":3}", loaded,
                                                                        loadedCamera),
              "invalid canvas accepted");
        check(saved == Serialization::SceneSerializer::serializeToByteArray(loaded, loadedCamera),
              "invalid canvas erased current data");

        const auto version = restored->getVersion();
        restored->setContentText("cache changed");
        check(restored->getVersion() > version, "data setter failed to invalidate rendered texture");
        const auto stable = restored->getVersion();
        restored->setContentText("cache changed");
        check(restored->getVersion() == stable, "unchanged data invalidated texture");

        const auto originalPrompt = editor->getContentText();
        {
            UI::ImageEditorSettingsDialog dialog(editor);
            auto *field = dialog.findChild<QPlainTextEdit *>();
            check(field != nullptr, "settings prompt missing");
            field->setPlainText("cancelled draft");
            dialog.reject();
        }
        check(editor->getContentText() == originalPrompt, "cancelled settings changed live node");

        const auto beforeState = Commands::EditorSettingsState::capture(*editor);
        auto afterState = beforeState;
        afterState.prompt = "new prompt";
        afterState.inputsA = {"new source"};
        Commands::EditorSettingsCommand change(editor, afterState);
        change.execute();
        editor->setEditorOutputImages({path.toStdString(), "", path.toStdString()});
        editor->setProperty("generation_token", "new job");
        change.undo();
        check(editor->getContentText() == beforeState.prompt && editor->getEditorOutputImages().size() == 3 &&
                  editor->getProperty("generation_token", "") == "new job",
              "settings undo rolled back generated results");
        change.execute();
        check(editor->getContentText() == "new prompt", "settings redo failed");

        editor->setEditorOutputChecked(0, false);
        editor->setEditorOutputChecked(2, true);
        auto selected = Services::exportFrames(*editor, false);
        check(selected.size() == 1 && selected[0].frame == 3, "export compacted or ignored selection");
        const auto zipPath = QCoreApplication::applicationDirPath() + "/editor-export-fixture.zip";
        check(Services::exportFramesZip(selected, zipPath).count == 1, "ZIP export failed");
        QFile zip(zipPath);
        check(zip.open(QIODevice::ReadOnly), "ZIP read failed");
        const auto originalZip = zip.readAll();
        zip.close();
        check(!Services::exportFramesZip({{1, dir.path() + "/missing.png"}}, zipPath).error.isEmpty(),
              "missing ZIP image accepted");
        zip.open(QIODevice::ReadOnly);
        check(zip.readAll() == originalZip, "failed ZIP replaced existing export");
        zip.close();
        check(Services::exportFramesFolder(selected, dir.path()).count == 1 &&
                  Services::exportFramesFolder(selected, dir.path()).count == 1,
              "folder collision did not preserve exports");

        std::cout << "PASS: editor document round trip, IDs, lifetime, frame planning, paging, B references, "
                     "frame prompt priority, per-frame masks, output processing, preview cache, version "
                     "invalidation, settings undo, frame export\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "editor_document_contracts: " << e.what() << '\n';
        return 1;
    }
}
