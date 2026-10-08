#include "app/ImageEditorModal.h"
#include "pixflow/ui/MainWindow.h"
#include "pixflow/capture/CaptureOverlayWidget.h"
#include "pixflow/hotkeys/HotkeyManager.h"
#include "pixflow/storage/ProjectSerializer.h"
#include "pixflow/layers/BitmapLayer.h"
#include <QApplication>
#include <QPainter>
#include <QSettings>
#include <QFontDatabase>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
}
int runPixFlowIntegrationTests(int argc, char** argv) {
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("PromptModifierTests");
    QCoreApplication::setApplicationName("PixFlowIntegration");
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguisb.ttf");
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguiemj.ttf");
    app.setFont(QFont("Segoe UI", 10));
    QTemporaryDir dir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    try {
        QImage image(640, 360, QImage::Format_ARGB32_Premultiplied);
        image.fill(QColor("#18253c"));
        { QPainter painter(&image);
          painter.fillRect(QRect(60, 60, 240, 180), QColor("#0284c7"));
          painter.setPen(Qt::white); painter.setFont(QFont("Segoe UI", 24));
          painter.drawText(QRect(20, 250, 600, 70), Qt::AlignCenter, "Prompt Modifier — Image Editor"); }
        const QString source = dir.path() + "/source.png";
        require(image.save(source), "fixture save");
        UI::ImageEditorModal modal(source);
        modal.show(); app.processEvents();
        auto* editor = modal.findChild<QuickCanvas::MainWindow*>();
        auto* tabs = modal.findChild<QTabWidget*>("imageEditorTabs");
        require(editor && tabs && tabs->count() == 2, "embedded editor and AI pages missing");
        require(!editor->isWindow(), "PixFlow opened a separate top-level window");
        require(editor->compositeImage() == image, "source pixels changed on import");
        UI::ImageEditorModal other(source);
        auto* otherEditor = other.findChild<QuickCanvas::MainWindow*>();
        auto& firstKeys = QuickCanvas::HotkeyManager::instance(editor);
        auto& secondKeys = QuickCanvas::HotkeyManager::instance(otherEditor);
        require(&firstKeys != &secondKeys, "modal commands share a registry");
        require(firstKeys.getCommand("tool.brush")->action->shortcutContext() == Qt::WidgetWithChildrenShortcut,
                "editor shortcuts leak outside the raster page");
        firstKeys.executeCommand("file.new");
        require(editor->documents().getDocumentCount() == 2 && otherEditor->documents().getDocumentCount() == 1,
                "command affected another modal");
        editor->documents().setActiveIndex(0);
        auto document = editor->documents().getActiveDocument();
        QImage patch(40, 30, QImage::Format_ARGB32_Premultiplied); patch.fill(Qt::red);
        auto layer = std::make_shared<QuickCanvas::BitmapLayer>("Annotation", patch);
        layer->setPosition(QPointF(20, 15)); document->getLayerStack().addLayer(layer);
        const QImage composite = editor->compositeImage();
        require(composite.pixelColor(25, 20) == QColor(Qt::red), "added layer absent from composite");
        const QString project = dir.path() + "/roundtrip.qcanvas";
        require(QuickCanvas::ProjectSerializer::saveProject(*document, project), "layered project save");
        auto loaded = QuickCanvas::ProjectSerializer::loadProject(project);
        require(loaded && loaded->getLayerStack().getLayerCount() == 2 && loaded->renderComposite() == composite,
                "layered project roundtrip changed pixels");
        modal.findChild<QPushButton*>("sendRasterToAiButton")->click();
        require(tabs->currentIndex() == 1 && QImage(modal.sourcePath()).convertToFormat(QImage::Format_ARGB32_Premultiplied) == composite, "raster to AI transfer");
        modal.findChild<QPushButton*>("sendAiToRasterButton")->click();
        require(tabs->currentIndex() == 0 && editor->compositeImage() == composite, "AI to raster transfer");
        require(document->getLayerStack().getLayerCount() == 2, "AI transfer destroyed original layers");
        const int beforeCapture = editor->documents().getDocumentCount();
        modal.startScreenCapture();
        require(modal.isVisible(), "region capture hid the editor");
        QuickCanvas::CaptureOverlayWidget* overlay = nullptr;
        for (auto* widget : QApplication::topLevelWidgets())
            if (auto* capture = qobject_cast<QuickCanvas::CaptureOverlayWidget*>(widget)) overlay = capture;
        require(overlay != nullptr, "capture overlay missing");
        emit overlay->regionCaptured(image); // Desktop API itself needs Windows manual acceptance.
        require(modal.isVisible() && editor->documents().getDocumentCount() == beforeCapture + 1,
                "capture result did not restore editor and create document");
        require(editor->compositeImage() == image, "screenshot insertion changed pixels");
        const int beforeCopy=editor->documents().getDocumentCount();
        modal.startScreenCapture(); emit overlay->regionCopied(image);
        require(modal.isVisible() && editor->documents().getDocumentCount()==beforeCopy,
                "clipboard-only capture restored editor or inserted a document");
        modal.show();
        other.show(); other.startScreenCapture();
        QuickCanvas::CaptureOverlayWidget* secondOverlay = nullptr;
        for (auto* widget : QApplication::topLevelWidgets())
            if (auto* capture = qobject_cast<QuickCanvas::CaptureOverlayWidget*>(widget); capture && capture != overlay)
                secondOverlay = capture;
        require(secondOverlay != nullptr, "second capture overlay missing");
        emit secondOverlay->captureCancelled();
        require(modal.isVisible() && other.isVisible(), "capture cancellation did not restore windows");
        editor->documents().setActiveIndex(0);
        app.processEvents();
        const QString preview = qEnvironmentVariable("PM_PIXFLOW_PREVIEW");
        if (!preview.isEmpty()) require(modal.grab().save(preview), "preview render failed");
        modal.findChild<QPushButton*>("applyRasterButton")->click();
        require(modal.isApplied() && modal.result() == QDialog::Accepted, "raster result not accepted");
        require(QImage(modal.outputPath()).convertToFormat(QImage::Format_ARGB32_Premultiplied) == composite && modal.maskPath().isEmpty(), "applied result incorrect");
        other.reject(); require(!other.isApplied(), "cancel marked result applied");
        QFile::remove(modal.outputPath());
        std::cout << "PixFlow modal integration passed: embedding, independent commands, layers, projects, AI transfer, output, cancel\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
