#include "app/Application.h"
#include "canvas/CanvasScene.h"
#include "canvas/CanvasTextController.h"
#include "canvas/EditorCanvasPaging.h"
#include "canvas/NodeFactory.h"
#include "rendering/NodeUiRenderer.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

static QString testFontFamily;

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
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

QString imageHash(const QImage& image) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    // Hash actual pixels, excluding possible scanline padding.
    for (int y = 0; y < image.height(); ++y)
        hash.addData(QByteArrayView(reinterpret_cast<const char*>(image.constScanLine(y)), image.width() * 4));
    return QString::fromLatin1(hash.result().toHex());
}

QJsonObject renderCases(const QString& outputDirectory) {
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
    auto record = [&](const QString& key, const Canvas::NodeEntity& node,
                      bool selected = false, bool hovered = false,
                      const Canvas::CanvasTextController* controller = nullptr) {
        const auto image = renderer.renderNodeImage(node, selected, hovered, controller);
        check(!image.isNull(), "Renderer returned an empty image");
        check(!cases.contains(key), "Duplicate rendering case");
        cases[key] = QJsonObject{{"width", image.width()}, {"height", image.height()}, {"sha256", imageHash(image)}};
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
    auto input = Canvas::NodeFactory::createImageInputNode(100, 0, 0, imagePath.toStdString());
    input->setBatchFiles({imagePath.toStdString(), imagePath.toStdString()});
    input->setCropBounds(0.1f, 0.15f, 0.7f, 0.65f);
    input->setFrames({QRectF(0, 0, 0.5, 1), QRectF(0.5, 0, 0.5, 1)});
    for (int mode = 0; mode < 4; ++mode) {
        input->setImageInputMode(mode);
        record(QString("image-input-mode-%1").arg(mode), *input, true, true);
    }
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
        record(QString("image-preview-%1").arg(int(kind)), *node, true, true);
    }
    Canvas::CanvasScene scene;
    auto text = Canvas::NodeFactory::createTextInputNode(103, 0, 0, "Editable text\nSecond line");
    scene.addEntity(text);
    Canvas::CanvasTextController controller;
    check(controller.startEditing(scene, text->getId(), "content"), "Cannot start text editing fixture");
    record("text-active-selection", *text, true, false, &controller);
    controller.cancelEditing();
    return cases;
}
}

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    try {
        check(application.arguments().size() >= 3, "Usage: NodeRenderingTests --capture|--compare manifest.json [image-directory]");
        const int fontId = QFontDatabase::addApplicationFont(
            QStringLiteral(PM_SOURCE_ROOT "/Fonts/pt-root-ui-vf/PT-Root-UI_Regular.ttf"));
        check(fontId >= 0, "Cannot load bundled rendering font");
        testFontFamily = QFontDatabase::applicationFontFamilies(fontId).value(0);
        check(!testFontFamily.isEmpty(), "Bundled font has no family");
        application.setFont(QFont(testFontFamily, 10));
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
            check(expected["qtVersion"] == manifest["qtVersion"], "Qt version differs from pixel baseline; review before recapturing");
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
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
