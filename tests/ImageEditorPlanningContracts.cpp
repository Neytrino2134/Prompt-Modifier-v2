#include "ImageContractStages.h"
void ImageEditorPlanningContracts(ImageContractFixture &fixture) {
    auto &dir = fixture.dir;
    auto &image = fixture.image;
    auto &path = fixture.path;
    auto &error = fixture.error;
    auto &editor = fixture.editor;
    editor = Canvas::NodeFactory::createImageEditorNode(1, 0, 0);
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
    check(plan.frames.first().request.images == QStringList({"first", "reference"}), "B combination lost");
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
    const double firstGapX = layout.leftX + (layout.leftW - 12) / 4 + 2;
    check(Canvas::EditorCanvasPaging::inputCell(*editor, {layout.leftX + 1, gridY + 2}) == 0 &&
              Canvas::EditorCanvasPaging::inputCell(*editor, {firstGapX, gridY + 2}) == -1,
          "input hit geometry disagrees with cell gap");
}
