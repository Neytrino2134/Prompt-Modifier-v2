#include "canvas/ImageOutputLayout.h"
#include "canvas/ImageInputLayout.h"
#include "canvas/ImageInputPreviewGeometry.h"
#include "canvas/TextInputLayout.h"
#include "canvas/ImageEditorLayout.h"
#include "canvas/NodeLayout.h"
#include "core/text/DataReaderNodeState.h"
#include "app/Application.h"
#include "canvas/CanvasScene.h"
#include "canvas/CanvasTextController.h"
#include "canvas/EditorCanvasPaging.h"
#include "canvas/NodeFactory.h"
#include "rendering/NodeUiRenderer.h"
#include "rendering/NodeAppearance.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QSettings>
#include "services/PreviewImageCache.h"
#include <iostream>
#include <stdexcept>

static QString testFontFamily;
void testNodeFingerprint();

// Isolate painting from MainWindow, QSettings and user font preferences.
// Both pre-refactor capture and post-refactor comparison use this same provider.
QFont App::Application::getMainFont(float size, QFont::Weight weight, bool italic) {
    QFont font(testFontFamily);
    font.setPointSizeF(size > 0.0f ? size : 10.0f);
    font.setWeight(weight);
    font.setItalic(italic);
    font.setStyleStrategy(static_cast<QFont::StyleStrategy>(QFont::PreferAntialias | QFont::PreferQuality));
    font.setHintingPreference(QFont::PreferFullHinting);
    return font;
}

namespace {
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

void testInteractiveResize() {
    Rendering::NodeUiRenderer renderer;
    auto node = Canvas::NodeFactory::createImageEditorNode(8800, 0, 0);
    const auto original = renderer.renderNodeImage(*node);
    renderer.setInteractiveResize(node->getId(), 1.0f);
    const auto interactive = renderer.renderNodeImage(*node);
    check(interactive.width() * 4 == original.width() && interactive.height() * 4 == original.height(),
          "Resize raster did not reduce UI upload area sixteen-fold");
    check(renderer.rasterScale(node->getId() + 1) == 4.0f, "Resize degraded unrelated node");
    renderer.setInteractiveResize(0);
    check(renderer.renderNodeImage(*node) == original, "Resize did not restore full-quality pixels");
    QTemporaryDir files;
    const auto path = files.filePath("original.png");
    QImage source(3072, 2048, QImage::Format_RGB32);
    source.fill(Qt::cyan);
    check(source.save(path), "Cannot save original cache fixture");
    auto &cache = Services::PreviewImageCache::instance();
    cache.clear();
    const auto decoded = cache.getOriginal(path);
    const int count = cache.decodeCount();
    check(decoded.size() == source.size(), "Original cache reduced source resolution");
    check(cache.getOriginal(path) == decoded && cache.decodeCount() == count,
          "Resize re-decoded unchanged original");
    source = QImage(1024, 768, QImage::Format_RGB32);
    source.fill(Qt::magenta);
    check(source.save(path), "Cannot replace original cache fixture");
    check(cache.getOriginal(path).size() == source.size() && cache.decodeCount() == count + 1,
          "Replaced original remained stale");
    if (qEnvironmentVariableIsSet("PM_RESIZE_BENCHMARK")) {
        for (float scale : {4.0f, 1.0f}) {
            renderer.setInteractiveResize(scale == 4.0f ? 0 : node->getId(), scale);
            QElapsedTimer timer;
            timer.start();
            for (int frame = 0; frame < 30; ++frame) {
                node->setSize(1040.0f + frame * 2, 700.0f + frame);
                check(!renderer.renderNodeImage(*node).isNull(), "Resize benchmark failed");
            }
            std::cout << "Resize CPU raster " << scale << "x: " << timer.nsecsElapsed() / 30000000.0
                      << " ms/frame\n";
        }
    }
}

QString imageHash(const QImage &image) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    // Hash actual pixels, excluding possible scanline padding.
    for (int y = 0; y < image.height(); ++y)
        hash.addData(
            QByteArrayView(reinterpret_cast<const char *>(image.constScanLine(y)), image.width() * 4));
    return QString::fromLatin1(hash.result().toHex());
}

void testTextInputLayout() {
    auto node = Canvas::NodeFactory::createTextInputNode(2198, 0, 0);
    Rendering::NodeUiRenderer renderer;
    for (auto size : {QSize(520, 340), QSize(380, 240), QSize(740, 500)}) {
        node->setSize(float(size.width()), float(size.height()));
        const Canvas::TextInputLayout layout(*node);
        check(layout.library().height() == 42, "Text library control is too small");
        check(layout.library().right() < layout.action(0).left(), "Text library and actions overlap");
        for (int i = 0; i < 3; ++i)
            check(layout.hit(layout.action(i).center()) == i + 1,
                  "Text action hit differs from painted control");
        check(layout.hit(layout.library().center()) == 0 && layout.hit(layout.field().center()) == -1,
              "Text library/field hit mismatch");
        check(Canvas::NodeLayout::getTextFields(*node).front().bounds == layout.field(),
              "Text field painting differs from editing geometry");
        check(layout.field().bottom() <= size.height() - 24, "Text field overlaps resize grip");
    }
    node->setHoveredEditorControl(-1);
    const auto idle = renderer.renderNodeImage(*node, false, false);
    node->setHoveredEditorControl(3);
    const auto hover = renderer.renderNodeImage(*node, false, false);
    check(imageHash(idle) != imageHash(hover), "Text control hover does not repaint");
}

void testSocketResizeInvariant() {
    auto node = Canvas::NodeFactory::createImageOutputNode(2199, 100, 200);
    Canvas::CanvasEntity *entity = node.get();
    for (float height : {530.0f, 900.0f}) {
        entity->setBounds({100, 200, 640, height});
        const auto &ports = node->getInputPorts();
        check(!ports.empty(), "Socket fixture has no inputs");
        const auto p = node->getPortWorldPosition(ports.front().id);
        const float y =
            ports.size() == 1 ? (node->getHeaderHeight() + height) * 0.5f : node->getHeaderHeight() + 12;
        check(p.x == 100 + Canvas::NodeVisualGeometry::frameInset && p.y == 200 + y,
              "Sockets stale after base setBounds");
        node->setCollapsed(true);
        check(node->getPortWorldPosition(ports.front().id).y == 200 + node->getHeaderHeight() * 0.5f,
              "Collapsed socket layout stale");
        node->setCollapsed(false);
        check(node->getBounds().height == height, "Expanded resized height lost");
        check(node->getPortWorldPosition(ports.front().id).y == p.y, "Expanded socket layout stale");
    }
    entity->setSize(700, 800);
    for (const auto &port : node->getOutputPorts())
        check(node->getPortWorldPosition(port.id).x == 800 - Canvas::NodeVisualGeometry::frameInset,
              "Output socket stale after base setSize");
}

void testImageOutputInteractionLayout() {
    auto node = Canvas::NodeFactory::createImageOutputNode(2200, 100, 200);
    for (float height : {530.0f, 800.0f}) {
        node->setSize(380, height);
        const Canvas::ImageOutputLayout layout(*node);
        const auto field = Canvas::NodeLayout::findTextField(*node, "content");
        check(field && field->bounds == layout.promptRect(), "Output prompt editing and painting disagree");
        check(layout.cursorAt(layout.promptRect().center(), true) == Qt::IBeamCursor,
              "Output prompt cursor is not text");
        check(layout.cursorAt(QPointF(5, layout.promptBoxY), true) == Qt::ArrowCursor,
              "Output padding cursor is not arrow");
        check(layout.cursorAt(QPointF(50, layout.autoDownloadY + 20), true) == Qt::PointingHandCursor,
              "Download switch cursor is not hand");
        check(layout.cursorAt(layout.centerCopy().center(), true) == Qt::PointingHandCursor,
              "Center copy cursor is not hand");
        for (int i = 0; i < 3; ++i) {
            const QPointF actual = layout.actionButton(i).center();
            check(layout.actionAt(actual) == i, "Rendered output action button cannot be hit");
            check(layout.actionAt(actual - QPointF(0, 28)) == -1,
                  "Output action still hits above rendered button");
            check(layout.cursorAt(actual, true) == Qt::PointingHandCursor,
                  "Output action cursor is not hand");
        }
        check(layout.cursorAt(QPointF(20, layout.imageBoxY + 40), true) == Qt::ArrowCursor,
              "Output image background cursor is not arrow");
        check(layout.promptRect().bottom() < layout.modelRect().top(), "Output prompt overlaps model card");
        check(layout.chainRect().bottom() <= height - 35 && layout.chainRect().right() <= 360,
              "Output controls crowd resize corner");
        for (int id : {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 20, 21, 22, 23}) {
            check(layout.controlAt(layout.control(id).center()) == id,
                  "Output rendered control cannot be hit");
            check(layout.cursorAt(layout.control(id).center(), false) == Qt::PointingHandCursor,
                  "Output control missing hand cursor");
        }
    }
    Rendering::NodeUiRenderer renderer;
    node->setSize(520, 800);
    const auto idle = renderer.renderNodeImage(*node, false, false);
    node->setHoveredEditorControl(1);
    check(imageHash(idle) != imageHash(renderer.renderNodeImage(*node, false, false)),
          "Output hover does not highlight control");
}

void testImageEditorLayout() {
    auto node = Canvas::NodeFactory::createImageEditorNode(2201, 0, 0);
    for (const auto size : {QSize(1040, 700), QSize(1400, 900)})
        for (bool sequence : {false, true}) {
            node->setSize(size.width(), size.height());
            node->setSequenceMode(sequence);
            const Canvas::ImageEditorLayout layout(*node);
            const auto field = Canvas::NodeLayout::findTextField(*node, "content");
            check(field && field->bounds == layout.prompt(),
                  "Editor prompt field differs from painted layout");
            check(layout.prompt().bottom() <= size.height() - 35, "Editor prompt crowds bottom corner");
            check(layout.run().right() < size.width() - 60 && layout.run().bottom() < size.height() - 35,
                  "Editor run button overlaps resize grip");
            for (int id : {0, 1, 2, 3, 4, 5, 6, 7, 10, 11, 12, 13, 20, 21, 22, 23, 30, 31})
                check(layout.controlAt(layout.control(id).center(), sequence) == id,
                      "Editor control hit region differs from painted button");
            for (int id : {32, 33, 34})
                check(layout.controlAt(layout.control(id).center(), sequence) == (sequence ? id : -1),
                      "Sequence hidden options still clickable");
        }
    node->setSequenceMode(false);
    node->setSize(1040, 700);
    Rendering::NodeUiRenderer renderer;
    const auto idle = renderer.renderNodeImage(*node, false, false);
    node->setHoveredEditorControl(1);
    const auto hovered = renderer.renderNodeImage(*node, false, false);
    check(imageHash(idle) != imageHash(hovered), "Editor control hover has no visual feedback");
}

void testOriginalImageLayers() {
    QTemporaryDir fixtures;
    check(fixtures.isValid(), "Cannot create original image fixture");
    QImage original(2048, 1024, QImage::Format_RGBA8888);
    original.fill(QColor(211, 87, 33));
    const QString path = fixtures.filePath("original.png");
    check(original.save(path), "Cannot save original image fixture");
    Rendering::ComPtr<ID3D11Device> device;
    Rendering::ComPtr<ID3D11DeviceContext> gpu;
    check(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                      D3D11_SDK_VERSION, &device, nullptr, &gpu)),
          "Cannot initialize WARP");
    Rendering::TextureManager textures;
    check(textures.initialize(device.Get(), gpu.Get()), "Cannot initialize texture manager");
    Rendering::NodeUiRenderer renderer;
    QImage groupImage(32, 32, QImage::Format_RGBA8888);
    groupImage.fill(Qt::blue);
    const auto smallPath = fixtures.filePath("small.png");
    check(groupImage.save(smallPath), "Cannot save group fixture");
    std::vector<std::shared_ptr<Canvas::NodeEntity>> group;
    std::vector<Rendering::ComPtr<ID3D11ShaderResourceView>> cardCache;
    for (int i = 0; i < 64; ++i) {
        auto node = Canvas::NodeFactory::createImageViewerNode(5000 + i, 0, 0, smallPath.toStdString());
        node->setSize(160, 120);
        node->setHeaderHidden(true);
        group.push_back(node);
        cardCache.emplace_back(renderer.getNodeTexture(node, &textures, false, false));
        check(cardCache.back() != nullptr, "Cannot warm group cache");
    }
    const auto textureCount = textures.getLoadedTextureCount();
    check(textureCount == 65, "64 nodes did not share one original GPU texture");
    const auto sharedKey = renderer.originalImageLayers(group.front()->getId()).front().textureKey;
    for (const auto &member : group)
        check(renderer.originalImageLayers(member->getId()).front().textureKey == sharedKey,
              "GPU image identity still depends on a node or slot");
    QElapsedTimer selectionTimer;
    selectionTimer.start();
    for (int frame = 0; frame < 30; ++frame)
        for (size_t i = 0; i < group.size(); ++i) {
            const bool selected = frame % 2 == 0;
            group[i]->setSelected(selected);
            group[i]->setHovered(frame % 3 == 0);
            check(renderer.getNodeTexture(group[i], &textures, selected, group[i]->isHovered()) ==
                      cardCache[i].Get(),
                  "Group selection or deselection reuploaded a card");
        }
    check(textures.getLoadedTextureCount() == textureCount, "Group selection allocated new textures");
    std::cout << "64-node selection cache: 30 toggles, zero texture replacements, "
              << selectionTimer.elapsed() << " ms\n";
    textures.setCurrentFrame(1);
    textures.getTextureSRV(sharedKey);
    textures.setCurrentFrame(2);
    textures.trimOriginalImageCache(0);
    check(textures.getTextureResource(sharedKey) != nullptr,
          "Original cache evicted the previous frame's working set");
    textures.setCurrentFrame(3);
    textures.trimOriginalImageCache(0);
    // getTextureResource above touched it in frame 2: wait one more frame.
    textures.setCurrentFrame(4);
    textures.trimOriginalImageCache(0);
    check(textures.getTextureResource(sharedKey) == nullptr && textures.getLoadedTextureCount() == 64,
          "Original cache failed to evict an inactive image or removed UI cards");
    check(renderer.getNodeTexture(group.front(), &textures, false, false) != nullptr &&
              textures.getTextureResource(sharedKey) != nullptr,
          "Returning to a node did not reload an evicted shared image");
    for (auto kind :
         {Canvas::NodeKind::ImageInput, Canvas::NodeKind::ImageViewer, Canvas::NodeKind::ImageOutput}) {
        auto node = Canvas::NodeFactory::createNode(kind, 1000 + int(kind), 0, 0);
        node->setImagePathA(path.toStdString());
        node->setOutputImagePath(path.toStdString());
        check(renderer.getNodeTexture(node, &textures, false, false) != nullptr,
              "Cannot render original image node");
        const auto &layers = renderer.originalImageLayers(node->getId());
        check(layers.size() == 1, "Original image is still baked into the card thumbnail");
        const auto key = layers.front().textureKey;
        const auto bounds = layers.front().rect;
        auto *resource = textures.getTextureResource(key);
        check(resource && !resource->isThumbnail && resource->width == 2048 && resource->height == 1024,
              "Original resolution was lost on GPU upload");
        D3D11_TEXTURE2D_DESC desc{};
        resource->texture->GetDesc(&desc);
        check(desc.MipLevels == 12, "Zoom-out mip chain missing");
        Rendering::ComPtr<ID3D11ShaderResourceView> cached = resource->srv;
        node->setHoveredHeaderButton(1);
        renderer.invalidateNode(node->getId());
        renderer.getNodeTexture(node, &textures, false, true);
        check(textures.getTextureSRV(key) == cached.Get(), "Hover unnecessarily reuploaded original pixels");
        const int decodes = Services::PreviewImageCache::instance().decodeCount();
        const auto size = node->getBounds();
        renderer.setInteractiveResize(node->getId(), 1.0f);
        node->setSize(size.width + 24, size.height + 18);
        check(renderer.getNodeTexture(node, &textures, false, false) != nullptr,
              "Interactive GPU card missing");
        const auto cardKey = "node_tex_" + std::to_string(node->getId());
        auto *live = textures.getTextureResource(cardKey);
        live->texture->GetDesc(&desc);
        check(desc.MipLevels == 1 && live->width == int(node->getBounds().width),
              "Interactive resize retained supersampling/mip generation");
        check(textures.getTextureSRV(key) == cached.Get() &&
                  Services::PreviewImageCache::instance().decodeCount() == decodes,
              "Resize decoded or reuploaded the original image");
        renderer.setInteractiveResize(0);
        renderer.getNodeTexture(node, &textures, false, false);
        auto *restored = textures.getTextureResource(cardKey);
        restored->texture->GetDesc(&desc);
        check(desc.MipLevels > 1 && restored->width == int(node->getBounds().width * 4),
              "GPU card did not restore full-quality mipmaps");
        node->setSize(size.width, size.height);
        Rendering::Nodes::ImagePreviewSink hole = [](const QImage &, const QString &, const QRectF &,
                                                     const QColor &) { return true; };
        const auto card = renderer.renderNodeImage(*node, false, false, nullptr, &hole);
        // Sample inside a grid cell, away from the deliberately opaque center guides.
        check(card.pixelColor(qRound((bounds.x() + bounds.width() * 0.3) * 4),
                              qRound((bounds.y() + bounds.height() * 0.4) * 4))
                      .alpha() == 0,
              "Card hides the original GPU image");
        check(card.pixelColor(80, 80).alpha() != 0, "Card chrome became transparent");
    }
}

QJsonObject renderCases(const QString &outputDirectory) {
    QTemporaryDir fixtures;
    check(fixtures.isValid(), "Cannot create rendering fixtures");
    const auto imagePath = fixtures.filePath("fixture.png");
    QImage asset(120, 80, QImage::Format_RGBA8888);
    asset.fill(QColor(32, 94, 143));
    {
        QPainter painter(&asset);
        painter.fillRect(QRect(0, 0, 60, 40), QColor(239, 83, 47));
        painter.fillRect(QRect(60, 40, 60, 40), QColor(43, 201, 124, 180));
    }
    check(asset.save(imagePath), "Cannot save rendering fixture");
    Rendering::NodeUiRenderer renderer;
    QJsonObject cases;
    auto record = [&](const QString &key, const Canvas::NodeEntity &node, bool selected = false,
                      bool hovered = false, const Canvas::CanvasTextController *controller = nullptr) {
        const auto image = renderer.renderNodeImage(node, selected, hovered, controller);
        check(!image.isNull(), "Renderer returned an empty image");
        check(!cases.contains(key), "Duplicate rendering case");
        cases[key] =
            QJsonObject{{"width", image.width()}, {"height", image.height()}, {"sha256", imageHash(image)}};
        if (!outputDirectory.isEmpty()) {
            check(QDir().mkpath(outputDirectory), "Cannot create image output directory");
            check(image.save(outputDirectory + "/" + key + ".png"), "Cannot write rendered image");
        }
    };
    for (int value = 0; value <= int(Canvas::NodeKind::BatchPrepare); ++value) {
        auto node = Canvas::NodeFactory::createNode(Canvas::NodeKind(value), value + 1, 0, 0);
        check(bool(node), "Factory returned an empty node");
        const auto key = QString("kind-%1").arg(value, 2, 10, QChar('0'));
        record(key + "-default", *node);
        node->setContentText("Fixture text / Тестовый текст\nSecond line");
        node->setProperty("instructions", "Keep the original composition");
        node->setHoveredHeaderButton(2);
        node->setResizeGripHovered(true);
        record(key + "-selected", *node, true, true);
        node->setCollapsed(true);
        record(key + "-collapsed", *node, false, true);
    }
    if (!outputDirectory.isEmpty()) {
        auto reader = Canvas::NodeFactory::createDataReaderNode(980, 0, 0);
        Core::Text::DataReaderNodeState state;
        state.text = "A cinematic landscape\nCamera: wide angle\nResolution: 2048 x 2048\n\nText and "
                     "original image references arrive together.";
        state.images = std::vector<std::string>(50, imagePath.toStdString());
        state.selectedImageIndex = 23;
        state.saveToNode(*reader);
        for (int view = 0; view < 3; ++view) {
            reader->setProperty("reader_view", std::to_string(view));
            check(renderer.renderNodeImage(*reader).save(outputDirectory +
                                                         QString("/data-reader-preview-%1.png").arg(view)),
                  "Cannot save reader UI review");
        }
    }
    auto input = Canvas::NodeFactory::createImageInputNode(100, 0, 0, imagePath.toStdString());
    input->setBatchFiles({imagePath.toStdString(), imagePath.toStdString()});
    input->setCropBounds(0.1f, 0.15f, 0.7f, 0.65f);
    input->setFrames({QRectF(0, 0, 0.5, 1), QRectF(0.5, 0, 0.5, 1)});
    for (int mode = 0; mode < 5; ++mode) {
        input->setImageInputMode(mode);
        record(QString("image-input-mode-%1").arg(mode), *input, true, true);
    }
    input->setImageInputMode(4);
    input->setBatchSubMode(0);
    record("image-input-batch-crop", *input, true, true);
    auto editor = Canvas::NodeFactory::createImageEditorNode(101, 0, 0);
    std::vector<std::string> frames(15, imagePath.toStdString());
    frames[3].clear();
    editor->setEditorInputImages(frames);
    editor->setEditorInputImagesB(frames);
    editor->setEditorOutputImages(frames);
    editor->setImagePathA(imagePath.toStdString());
    editor->setImagePathB(imagePath.toStdString());
    editor->setOutputImagePath(imagePath.toStdString());
    editor->setEditorInputChecked(1, false);
    editor->setEditorOutputChecked(2, false);
    record("editor-populated", *editor, true);
    editor->setBatchApiMode(true);
    editor->setGenerating(true);
    editor->setAutoInsertIntoNode(false);
    editor->setProperty("editor_create_zip", "1");
    record("editor-running-batch", *editor, false, true);
    Canvas::EditorCanvasPaging::turn(*editor, false, 1);
    Canvas::EditorCanvasPaging::turn(*editor, true, 1);
    record("editor-second-page", *editor);
    editor->setProperty("editor_source_bank", "B");
    record("editor-source-b", *editor, true);
    for (const auto kind : {Canvas::NodeKind::ImageViewer, Canvas::NodeKind::ImageOutput}) {
        auto node = Canvas::NodeFactory::createNode(kind, 102, 0, 0);
        node->setImagePathA(imagePath.toStdString());
        node->setOutputImagePath(imagePath.toStdString());
        node->addHistoryOutput(imagePath.toStdString());
        if (kind == Canvas::NodeKind::ImageOutput)
            node->setImageAreaHovered(true);
        record(QString("image-preview-%1").arg(int(kind)), *node, true, true);
    }
    Canvas::CanvasScene scene;
    auto text = Canvas::NodeFactory::createTextInputNode(103, 0, 0, "Editable text\nSecond line");
    scene.addEntity(text);
    Canvas::CanvasTextController controller;
    check(controller.startEditing(scene, text->getId(), "content"), "Cannot start text editing fixture");
    record("text-active-selection", *text, true, false, &controller);
    controller.cancelEditing();
    auto filled = Canvas::NodeFactory::createNode(Canvas::NodeKind::Note, 5101, 0, 0);
    Rendering::NodeAppearance::filledIcons = true;
    record("header-filled", *filled);
    filled->setHoveredHeaderButton(2);
    record("header-filled-selected", *filled, true, true);
    filled->setHeaderHidden(true);
    record("header-filled-hidden", *filled);
    Rendering::NodeAppearance::filledIcons = false;
    for (int size : {32, 24, 18})
        for (int mode = 0; mode < 4; ++mode) {
            Canvas::NodeVisualGeometry::buttonSize = size;
            Canvas::NodeVisualGeometry::controlRadius = std::array<float, 4>{0, 3, 7, 10}[mode];
            Canvas::NodeVisualGeometry::frameRadius = std::array<float, 4>{0, 8, 15, 22}[mode];
            filled->setHeaderHidden(false);
            filled->updatePortLayout();
            record(QString("geometry-%1-radius-%2").arg(size).arg(mode), *filled, true);
        }
    Canvas::NodeVisualGeometry::buttonSize = 32;
    Canvas::NodeVisualGeometry::controlRadius = 7;
    Canvas::NodeVisualGeometry::frameRadius = 15;
    return cases;
}
} // namespace

int main(int argc, char **argv) {
    QApplication application(argc, argv);
    try {
        check(application.arguments().size() >= 3,
              "Usage: NodeRenderingTests --capture|--compare manifest.json [image-directory]");
        const int fontId = QFontDatabase::addApplicationFont(
            QStringLiteral(PM_SOURCE_ROOT "/Fonts/pt-root-ui-vf/PT-Root-UI_Regular.ttf"));
        check(fontId >= 0, "Cannot load bundled rendering font");
        testFontFamily = QFontDatabase::applicationFontFamilies(fontId).value(0);
        check(!testFontFamily.isEmpty(), "Bundled font has no family");
        // Register the complete bundled family, as Application does. A fresh
        // Windows/Qt installation must not depend on previously installed faces.
        const QDir fontDirectory(QStringLiteral(PM_SOURCE_ROOT "/Fonts/pt-root-ui-vf"));
        for (const auto &fontFile : fontDirectory.entryList({"*.ttf"}, QDir::Files))
            check(QFontDatabase::addApplicationFont(fontDirectory.filePath(fontFile)) >= 0,
                  "Cannot load bundled font face");
        // The offscreen backend does not discover Windows symbol fonts itself.
        for (const auto &fontFile : {QStringLiteral("seguisym.ttf"), QStringLiteral("seguiemj.ttf")}) {
            const auto path = QDir(qEnvironmentVariable("WINDIR") + "/Fonts").filePath(fontFile);
            if (QFile::exists(path))
                QFontDatabase::addApplicationFont(path);
        }
        application.setFont(QFont(testFontFamily, 10));
        QTemporaryDir modelSettings;
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, modelSettings.path());
        testTextInputLayout();
        testInteractiveResize();
        testNodeFingerprint();
        testSocketResizeInvariant();
        testImageOutputInteractionLayout();
        testImageEditorLayout();
        testOriginalImageLayers();
        for (float width : {600.f, 640.f, 1000.f}) {
            auto input = Canvas::NodeFactory::createImageInputNode(987, 0, 0);
            input->setSize(width, 860);
            for (int mode = 0; mode < 5; ++mode) {
                input->setImageInputMode(mode);
                const Canvas::ImageInputLayout layout(*input);
                for (int tab = 0; tab < 5; ++tab)
                    check(layout.controlAt(layout.modeTab(tab).center(), mode) == tab,
                          "Five mode tabs do not have independent hit targets");
                check(layout.dropZone().bottom() < layout.sourcePanel().top(),
                      "Input settings or preview overlap its attachment strip");
                check(std::abs(layout.dropZone().top() - layout.modeTab(0).bottom() - 8) < .01,
                      "Input image window is not immediately below the mode tabs");
                if (mode != 0)
                    check(layout.settingsPanel().top() > layout.dropZone().bottom() &&
                              layout.settingsPanel().bottom() < layout.sourcePanel().top(),
                          "Frame controls are not below the preview");
                const auto viewport = layout.imageViewport();
                check(std::abs(viewport.width() - layout.dropZone().width() * .9) < .01 &&
                          std::abs(viewport.height() - layout.dropZone().height() * .9) < .01,
                      "Preview does not reserve five percent on each side");
                input->setCropBounds(.1, .1, .8, .8);
                input->setFrames({QRectF(.1, .1, .8, .8)});
                const Canvas::ImageInputPreviewGeometry geometry(*input, QSize(120, 80));
                const auto frame = geometry.viewRect(QRectF(.1, .1, .8, .8));
                if (mode == 0)
                    check(geometry.cursorAt(frame.center()) == Qt::OpenHandCursor,
                          "Original source cursor advertises editing");
                else {
                    check(geometry.cursorAt(frame.topLeft()) == Qt::SizeFDiagCursor &&
                              geometry.cursorAt(frame.topRight()) == Qt::SizeBDiagCursor &&
                              geometry.cursorAt(QPointF(frame.center().x(), frame.top())) ==
                                  Qt::SizeVerCursor &&
                              geometry.cursorAt(QPointF(frame.left(), frame.center().y())) ==
                                  Qt::SizeHorCursor &&
                              geometry.cursorAt(frame.center()) == Qt::SizeAllCursor,
                          "Crop/frame cursor does not match the available gesture");
                }
                check(layout.sourcePanel().top() > layout.assetSetPanel().bottom() &&
                          layout.sourcePanel().bottom() < layout.action(0).top(),
                      "Image collection overlaps its options or footer");
                check(std::abs(layout.nodeH - 16 - layout.settingsY - 530) < .01,
                      "Image Input lower section must remain 530 logical pixels");
                if (mode != 0)
                    check(!layout.sourcePanel().intersects(layout.resultPanel()) &&
                              layout.sourcePanel().top() == layout.resultPanel().top(),
                          "Source and output grids are not separate columns");
                if (mode != 0)
                    check(layout.controlAt(layout.outputIncludeToggle().center(), mode) ==
                              Canvas::ImageInputLayout::ToggleIncludeOrig,
                          "Output original/processed toggle hit target is missing");
                if (mode == 4)
                    check(layout.controlAt(layout.processBatchOutput().center(), mode) ==
                              Canvas::ImageInputLayout::ProcessBatchOutput,
                          "Batch Output process-all hit target is missing");
                if (mode >= 1 && mode <= 3) {
                    check(layout.hasCollectionDivider() &&
                              layout.controlAt(layout.collectionDivider().center(), mode) ==
                                  Canvas::ImageInputLayout::CollectionDivider &&
                              geometry.cursorAt(layout.collectionDivider().center()) == Qt::SizeVerCursor,
                          "Editable collection divider geometry or cursor is missing");
                    check(std::abs(layout.sourcePanel().top() - layout.minimumSourceY) < .01,
                          "Single crop, frames or grid collection does not expand to its controls");
                    input->setProperty(layout.collectionHeightKey(), "160");
                    const Canvas::ImageInputLayout compact(*input);
                    check(std::abs(compact.sourcePanel().height() - 160) < .01 &&
                              compact.sourcePanel().bottom() == layout.sourcePanel().bottom(),
                          "Saved collection height did not move the horizontal divider");
                    input->setProperty(layout.collectionHeightKey(), "0");
                } else {
                    check(!layout.hasCollectionDivider(),
                          "Collection divider leaked into Original or Batch mode");
                }
                check(layout.controlAt(layout.sourceAction(0).center(), mode) ==
                          Canvas::ImageInputLayout::AddImages,
                      "Add Images hover and click geometry disagree");
            }
        }
        {
            Canvas::NodeEntity node(5100, Canvas::NodeKind::Note, "Resize grip", {0, 0, 360, 260});
            Rendering::NodeUiRenderer renderer;
            QString previous;
            const auto previewDirectory = application.arguments().value(3);
            for (float radius : {0.f, 8.f, 15.f, 22.f}) {
                Canvas::NodeVisualGeometry::frameRadius = radius;
                node.setResizeGripHovered(false);
                const auto idle = renderer.renderNodeImage(node, false, false);
                node.setResizeGripHovered(true);
                const auto hover = renderer.renderNodeImage(node, false, false);
                const auto corner = QRect(hover.width() - 128, hover.height() - 128, 128, 128);
                // Subtract unchanged body/frame pixels: only the actual grip
                // responds to hover, so frame rounding alone cannot pass this.
                QImage mask(128, 128, QImage::Format_RGBA8888);
                mask.fill(Qt::transparent);
                int visible = 0;
                for (int y = 0; y < 128; ++y)
                    for (int x = 0; x < 128; ++x)
                        if (idle.pixel(corner.x() + x, corner.y() + y) !=
                            hover.pixel(corner.x() + x, corner.y() + y)) {
                            mask.setPixelColor(x, y, Qt::cyan);
                            ++visible;
                        }
                check(visible > 50, "Resize grip disappeared inside rounded frame");
                const auto hash = imageHash(mask);
                check(previous.isEmpty() || hash != previous, "Resize grip does not adapt to node radius");
                previous = hash;
                if (!previewDirectory.isEmpty()) {
                    QDir().mkpath(previewDirectory);
                    hover.copy(corner).save(previewDirectory + QString("/resize-grip-%1.png").arg(radius));
                }
            }
            Canvas::NodeVisualGeometry::frameRadius = 15.f;
        }
        for (int size : {32, 24, 18})
            for (float width : {220.f, 260.f, 320.f, 360.f, 380.f, 680.f, 1040.f, 1600.f}) {
                Canvas::NodeVisualGeometry::buttonSize = size;
                const Canvas::NodeHeaderLayout layout(width);
                check(std::abs(width - layout.button(0).right() - layout.button(0).top()) < 0.001,
                      "Close button padding is asymmetric");
                if (!layout.singleRow()) {
                    for (int id : {0, 1, 2})
                        check(layout.button(id).top() == 10,
                              "Window and connection actions left the first row");
                    check(layout.button(3).top() >= layout.secondRowY(),
                          "Duplicate Node did not remain on the second row");
                }
                for (int id = 0; id < 13; ++id) {
                    const auto r = layout.button(id);
                    check(r.width() == size && r.height() == size,
                          "Header button is not the requested square size");
                    check(r.left() >= 0 && r.right() <= width && r.bottom() <= layout.height(),
                          "Header control outside panel");
                    check(layout.hit(r.center().x(), r.center().y()) == id,
                          "Header hit area does not match drawing");
                    for (int other = id + 1; other < 13; ++other)
                        check(!r.intersects(layout.button(other)), "Header controls overlap");
                    check(!r.intersects(layout.title()), "Header controls overlap title");
                }
            }
        Canvas::NodeVisualGeometry::buttonSize = 32;
        {
            Canvas::NodeEntity node(5001, Canvas::NodeKind::Note, "Header fixture", {0, 0, 360, 260});
            Rendering::NodeUiRenderer renderer;
            const auto shown = renderer.renderNodeImage(node, false, false);
            node.setHeaderHidden(true);
            const auto hidden = renderer.renderNodeImage(node, false, false);
            check(hidden.size() == shown.size(), "Hide Panel resized the node");
            const float pixelScale = hidden.width() / node.getBounds().width;
            const int sampleX = qRound(180 * pixelScale);
            check(hidden.pixelColor(sampleX, qRound(10 * pixelScale)) !=
                      shown.pixelColor(sampleX, qRound(10 * pixelScale)),
                  "Header banner is still painted");
            check(hidden.pixelColor(sampleX, qRound(10 * pixelScale)) == QColor(22, 34, 49),
                  "Hidden panel drag strip is missing");
            check(hidden.pixelColor(sampleX, qRound(24 * pixelScale)) == QColor(21, 28, 40),
                  "Hidden panel strip overlaps body");
            check(Canvas::NodeHeaderLayout::restoreButton().bottom() < node.getHeaderHeight(),
                  "Compact eye overlaps node body");
            const auto previewDirectory = application.arguments().value(3);
            if (!previewDirectory.isEmpty()) {
                QDir().mkpath(previewDirectory);
                hidden.save(previewDirectory + "/header-hidden-preview.png");
            }
            node.setHoveredHeaderButton(12);
            check(renderer.renderNodeImage(node, false, false) != hidden,
                  "Show Panel hover control is missing");
            node.setHoveredHeaderButton(-1);
            node.setHeaderHidden(false);
            check(renderer.renderNodeImage(node, false, false) == shown,
                  "Show Panel failed to restore original pixels");
        }
        const auto args = application.arguments();
        const auto actual = renderCases(args.value(3));
        const QJsonObject manifest{{"qtVersion", qVersion()}, {"font", testFontFamily}, {"cases", actual}};
        QFile file(args[2]);
        if (args[1] == "--capture") {
            check(file.open(QIODevice::WriteOnly), "Cannot write rendering manifest");
            const auto bytes = QJsonDocument(manifest).toJson(QJsonDocument::Indented);
            check(file.write(bytes) == bytes.size(), "Incomplete manifest write");
        } else {
            check(args[1] == "--compare", "Unknown rendering test mode");
            check(file.open(QIODevice::ReadOnly), "Cannot read rendering baseline");
            const auto expected = QJsonDocument::fromJson(file.readAll()).object();
            check(expected["qtVersion"] == manifest["qtVersion"],
                  "Qt version differs from pixel baseline; review before recapturing");
            check(expected["font"] == manifest["font"], "Font differs from pixel baseline");
            const auto reference = expected["cases"].toObject();
            check(reference.size() == actual.size(), "Rendering scenario count changed");
            bool equal = true;
            for (auto it = actual.begin(); it != actual.end(); ++it) {
                if (reference[it.key()] != it.value()) {
                    std::cerr << "Rendering changed: " << it.key().toStdString() << '\n';
                    equal = false;
                }
            }
            check(equal, "Pixels or dimensions differ from pre-refactor rendering");
        }
        std::cout << actual.size() << " rendering cases passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
