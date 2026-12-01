#include "GenerationPanels.h"
#include "PromptLibraryPanel.h"
#include "DictationDialog.h"
#include "canvas/TextInputLayout.h"
#include <QTemporaryDir>
#include "ClipboardHub.h"
#include "GenerationOptionPanel.h"
#include "services/ModelCatalog.h"
#include <QTreeWidget>
#include <QKeySequenceEdit>
#include <QElapsedTimer>
#include <iostream>
#include "../services/ClipboardHistory.h"
#include <QListWidget>
#include "GlassAppearance.h"
#include "HeaderAppearance.h"
#include "HeaderActionRow.h"
#include "services/StoragePaths.h"
#include "services/ImageInputService.h"
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
#include "ClipboardHub.h"
#include "clipboardhub/DownloadSorter.h"
#include "NotificationCenter.h"
#include "ImageEditorModal.h"
#include "ImageEditorSettingsDialog.h"
#include "../rendering/NodeUiRenderer.h"
#include "../canvas/EditorCanvasPaging.h"
#include "../canvas/ImageEditorLayout.h"
#include "../canvas/ImageOutputLayout.h"
#include "Application.h"
#include "ApiKeyDialog.h"
#include "SettingsDialog.h"
#include "HistoryModal.h"
#include "CatalogModal.h"
#include "PromptLibraryDialog.h"
#include <QEventLoop>
#include <QTimer>
#include <QScrollBar>
#include <QCheckBox>
#include <QTabBar>
#include <QTableWidget>
#include <QSettings>
#include <QStyleOptionButton>
#include "rendering/NodeAppearance.h"
#include <QSlider>
#include <cmath>
#include "TaskQueueModal.h"
#include "StatisticsModal.h"
#include "WelcomeScreenDialog.h"
#include "ImageViewerModal.h"
#include "HelpModal.h"
#include "../commands/EntityCommands.h"
#include "../services/GraphExecutionEngine.h"
#include "services/DataReaderPayload.h"
#include "modelviewer/GlbPreviewSession.h"
#include "../services/ImageRecipeRestore.h"
#include "../services/BatchImageService.h"
#include "../serialization/SceneSerializer.h"
#include "../canvas/NodeFactory.h"

#include <QMenuBar>
#include <QMenu>
#include <QStatusBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include "../pixflow/capture/CaptureOverlayWidget.h"
#include <QStyleFactory>
#include <QStandardPaths>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <QKeyEvent>
#include <QGraphicsDropShadowEffect>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace App {

bool MainWindow::verifyNativeWorkspace(QString *error) {
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (!m_canvasWidget->rendererReady())
        return fail("Direct3D 11 initialization failed.");
    auto settleFrames = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
    if (QCoreApplication::arguments().contains("--download-sorter-only")) {
        QTemporaryDir fixture;
        const auto input = fixture.filePath("fixture.png");
        QImage image(10, 10, QImage::Format_RGB32);
        image.fill(Qt::blue);
        if (!fixture.isValid() || !image.save(input)) return fail("Cannot create download fixture.");
        m_downloadSorter->configure({{"root", fixture.path()}, {"notify", false}, {"enabled", false}});
        showClipboardHub();
        m_clipboardHub->setCompactMode(false, false);
        auto* modes = m_clipboardHub->findChild<QTabBar*>("clipboardHubModes");
        if (!modes || modes->count() != 2) return fail("Clipboard HUB mode switch is missing.");
        modes->setCurrentIndex(1);
        auto* page = m_clipboardHub->findChild<QWidget*>("downloadSorterPage");
        auto* active = page ? page->findChild<QCheckBox*>("downloadSortEnabled") : nullptr;
        auto* intensive = page ? page->findChild<QCheckBox*>("downloadSortIntensive") : nullptr;
        auto* scan = page ? page->findChild<QPushButton*>("downloadSortScan") : nullptr;
        auto* rules = page ? page->findChild<QTableWidget*>("downloadSortFormats") : nullptr;
        auto* history = page ? page->findChild<QTableWidget*>("downloadSortHistory") : nullptr;
        if (!page || !page->isVisible() || !active || !intensive || !scan || !rules || !history)
            return fail("Download sorter controls are missing.");
        const auto wait = [&](auto ready) {
            QElapsedTimer timer;
            timer.start();
            while (!ready() && timer.elapsed() < 12000) settleFrames(30);
            return ready();
        };
        if (!wait([&]{ return rules->rowCount() == 1 && rules->item(0, 1)->text() == ".png"; }) ||
            active->isChecked() || intensive->isChecked() || !scan->isEnabled())
            return fail("Sorter panel didn't show the detected PNG rule with automation off.");
        intensive->click();
        scan->click();
        if (!wait([&]{ return history->rowCount() == 1 && QFileInfo::exists(fixture.filePath("PNG/fixture.png")); }) ||
            QFileInfo::exists(input) || rules->item(0, 2)->text() != "1")
            return fail("Manual sorting, history, or destination count didn't update.");
        modes->setCurrentIndex(0);
        if (page->isVisible()) return fail("Couldn't return to the Clipboard page.");
        m_clipboardHub->setCompactMode(true, false);
        if (modes->isVisible() || m_clipboardHub->width() > 500) return fail("Sorter enlarged the Mini HUB.");
        m_clipboardHub->setCompactMode(false, false);
        m_clipboardHub->hide();
        return true;
    }
    if (QCoreApplication::arguments().contains("--glb-node-only")) {
        auto& scene = m_canvasWidget->getScene();
        scene.clear();
        m_canvasWidget->getCamera().setPosition(240,270);
        m_canvasWidget->getCamera().setZoom(1);
        auto viewer = Canvas::NodeFactory::createThreeDViewerNode(scene.generateId(),30,30);
        viewer->setProperty("threed_model_url","cube");
        scene.addEntity(viewer);
        m_canvasWidget->update();
        auto& preview = ModelViewer::CanvasPreviews::instance().session(viewer->getId());
        QElapsedTimer wait;
        wait.start();
        while (preview.frame().isNull() && wait.elapsed()<4000) settleFrames(25);
        if (preview.frame().isNull()) return fail("The 3D Viewer node did not render its cube.");
        const auto first=preview.frame();
        viewer->setProperty("threed_yaw","78");
        m_canvasWidget->update();
        wait.restart();
        while ((preview.frame().isNull() || preview.frame()==first) && wait.elapsed()<4000) settleFrames(25);
        if (preview.frame().isNull() || preview.frame()==first) return fail("Orbit did not change the 3D Viewer frame.");
        return true;
    }
    if (QCoreApplication::arguments().contains("--editor-batch-routing-only")) {
        QTemporaryDir fixtures;
        QImage image(24, 16, QImage::Format_RGB32);
        image.fill(Qt::blue);
        const auto first = fixtures.filePath("batch-1.png");
        const auto third = fixtures.filePath("batch-3.png");
        if (!image.save(first)) return fail("Cannot create first Batch image fixture.");
        image.fill(Qt::green);
        if (!image.save(third)) return fail("Cannot create third Batch image fixture.");

        auto& scene = m_canvasWidget->getScene();
        auto editor = Canvas::NodeFactory::createImageEditorNode(scene.generateId(), 0, 0);
        auto relay = Canvas::NodeFactory::createRerouteDotNode(scene.generateId(), 1400, 0, Canvas::PortDataType::Any);
        auto input = Canvas::NodeFactory::createImageInputNode(scene.generateId(), 1500, 0);
        auto reader = Canvas::NodeFactory::createDataReaderNode(scene.generateId(), 2200, 0);
        editor->setSequenceMode(true);
        editor->setEditorInputImages({first.toStdString(), first.toStdString(), third.toStdString()});
        editor->setProperty("generation_token", "batch-routing-fixture");
        for (const auto& node : {editor, relay, input, reader}) scene.addEntity(node);
        using Canvas::PortDataType;
        if (!scene.addConnection(editor->getId(), "out_sequence", relay->getId(), "in", PortDataType::Any) ||
            !scene.addConnection(relay->getId(), "out", input->getId(), "in_image", PortDataType::Any) ||
            !scene.addConnection(input->getId(), "out_image", reader->getId(), "in_data", PortDataType::Any))
            return fail("Cannot connect the Batch routing fixture.");

        // The completion callback uses this same path to apply unordered replies to their frame slots.
        applyImageResults(m_activeTabId, editor->getId(), "batch-routing-fixture", {{2, third}, {0, first}});
        const QStringList expected{first, third};
        const std::vector<std::string> expectedPaths{first.toStdString(), third.toStdString()};
        settleFrames(100);
        using Services::DataReaderPayload::snapshot;
        if (snapshot(scene, editor->getId(), "out_image").imagePaths() != expected ||
            input->getBatchFiles() != expectedPaths ||
            Core::Text::DataReaderNodeState::fromNode(*reader).images != expectedPaths)
            return fail("Batch completion did not propagate the ordered sequence through the live canvas.");

        const QScopedValueRollback<bool> batchMode(Canvas::NodeEntity::globalBatchMode(), true);
        input->setBatchFiles({});
        input->setImagePathA("");
        bool complete = false;
        bool success = false;
        QString message;
        std::vector<std::string> graphPaths;
        auto& graph = Services::GraphExecutionEngine::instance();
        const auto taskCount = Services::GenerationQueue::instance().tasks().size();
        graph.executeGraph(scene, [&](bool ok, const QString& output) {
            complete = true;
            success = ok;
            message = output;
            graphPaths = Core::Text::DataReaderNodeState::fromNode(*reader).images;
        }, m_activeTabId, reader->getId());
        QElapsedTimer timeout;
        timeout.start();
        while (!complete && timeout.elapsed() < 5000) settleFrames(25);
        if (!complete) graph.cancelExecution();
        if (!complete || !success || graphPaths.size() != 2 ||
            QImage(QString::fromStdString(graphPaths[0])).pixelColor(0, 0) != Qt::blue ||
            QImage(QString::fromStdString(graphPaths[1])).pixelColor(0, 0) != Qt::green ||
            Services::GenerationQueue::instance().tasks().size() != taskCount)
            return fail("Graph did not forward the stored Batch frames: " + message);

        editor->setSequenceMode(false);
        if (snapshot(scene, editor->getId(), "out_image").imagePaths() != QStringList{first})
            return fail("Single-image editor output changed when sequence mode was disabled.");
        return true;
    }
    if (QCoreApplication::arguments().contains("--image-toolbar-only"))
        return m_canvasWidget->verifyUndoRedoInteractions(error);
    if (QCoreApplication::arguments().contains("--image-manifest-only")) {
        QTemporaryDir fixture;
        const auto path = fixture.filePath("input.png");
        QImage image(16, 12, QImage::Format_RGB32);
        image.fill(Qt::red);
        if (!fixture.isValid() || !image.save(path)) return fail("Cannot write Image Input export fixture.");
        auto input = Canvas::NodeFactory::createImageInputNode(1, 0, 0);
        input->setAssetName("Example Pack");
        input->setImageInputMode(4);
        input->setBatchSubMode(1);
        const QDateTime exportedAt(QDate(2026, 1, 2), QTime(3, 4, 5));
        const auto manifest = Services::ImageInputService::manifestName(*input);
        const auto archive = fixture.filePath(Services::ImageInputService::archiveName(*input, 1, exportedAt));
        const QString frameName = "Example_Pack_001_2x2/Example_Pack_001_001.png";
        if (manifest != "Example_Pack_Batch_MultiGrid_Manifest.json" ||
            Services::exportFramesZip({{1, path, frameName}}, archive, "Example Pack", manifest).count != 1)
            return fail("Batch manifest or ZIP export failed.");
        QFile exportedZip(archive);
        if (!exportedZip.open(QIODevice::ReadOnly)) return fail("Batch ZIP could not be reopened.");
        const auto zipBytes = exportedZip.readAll();
        if (!zipBytes.contains(manifest.toUtf8()) || !zipBytes.contains(frameName.toUtf8()))
            return fail("Batch ZIP omitted the named manifest or its frame path.");
        input->setImageInputMode(2);
        if (Services::ImageInputService::manifestName(*input) !=
            "Example_Pack_Multiple_Frames_Manifest.json")
            return fail("Multiple Frames manifest used the wrong mode.");
        return true;
    }
    if (QCoreApplication::arguments().contains("--glass-only"))
        return verifyNativeGlass(error);
    const bool generationPanelsOnly = QCoreApplication::arguments().contains("--generation-panels-only");
    if (!generationPanelsOnly && !m_canvasWidget->verifyUndoRedoInteractions(error))
        return false;
    const bool benchmarkOnly = QCoreApplication::arguments().contains("--resize-benchmark-only");
    if ((benchmarkOnly || qEnvironmentVariableIsSet("PM_RESIZE_BENCHMARK")) &&
        !m_canvasWidget->verifyResizePerformance(error))
        return false;
    // Normal workspace smoke still executes all desktop/clipboard stages.
    if (benchmarkOnly)
        return true;
    struct RestoreNotifications {
        bool enabled = UI::NotificationPreferences::enabled();
        int duration = UI::NotificationPreferences::seconds();
        ~RestoreNotifications() { UI::NotificationPreferences::set(enabled, duration); }
    } restoreNotifications;
    UI::NotificationPreferences::set(true, 6);
    toggleGenerationPanel(false);
    settleFrames(230);
    if (!m_taskPanel->isVisible() || m_historyPanel->isVisible() || m_taskPanel->tabs()->count() != 3)
        return fail("Task queue must open as a side panel with Queue, Batch and 3D tabs.");
    QMetaObject::invokeMethod(m_taskPanel, "switchPanelRequested");
    settleFrames(230);
    if (!m_historyPanel->isVisible() || m_taskPanel->isVisible() || m_historyPanel->tabs()->count() != 2)
        return fail("History cross-navigation must open Gallery and Statistics panel.");
    if (m_historyPanel->geometry().right() != m_canvasWidget->width() - 9)
        return fail("History panel is not anchored to canvas right edge.");
    m_historyPanel->tabs()->setCurrentIndex(1);
    m_historyPanel->openDetailedStatistics();
    bool details = false;
    for (auto *dialog : findChildren<QDialog *>())
        if (dialog->windowTitle() == "Detailed Generation Statistics & Filters") {
            details = true;
            dialog->close();
        }
    if (!details)
        return fail("Detailed generation statistics modal missing.");
    if (generationPanelsOnly) {
        m_historyPanel->tabs()->setCurrentIndex(0);
        settleFrames(50);
        auto* gallery = m_historyPanel->findChild<QListWidget*>("generationGallery");
        if (!gallery || !gallery->isVisible() || gallery->layoutMode() != QListView::Batched)
            return fail("Generation gallery did not use the batched list view.");
        toggleGenerationPanel(false);
        settleFrames(230);
        for (const auto& [tab, name] : {std::pair{0, "queueTaskCards"}, {1, "batchJobCards"}, {2, "threeDModelCards"}}) {
            m_taskPanel->tabs()->setCurrentIndex(tab);
            settleFrames(50);
            auto* list = m_taskPanel->findChild<QListWidget*>(name);
            if (!list || !list->isVisible() || list->layoutMode() != QListView::Batched || list->count() == 0)
                return fail(QString("Generation list failed to populate: %1").arg(name));
        }
        return true;
    }
    const auto panelReview = qEnvironmentVariable("PM_UI_CAPTURE");
    if (!panelReview.isEmpty()) {
        QDir().mkpath(panelReview);
        m_historyPanel->grab().save(panelReview + "/history-statistics-panel.png");
        m_historyPanel->tabs()->setCurrentIndex(0);
        m_historyPanel->grab().save(panelReview + "/history-gallery-panel.png");
        toggleGenerationPanel(false);
        m_taskPanel->grab().save(panelReview + "/task-queue-panel.png");
        m_taskPanel->tabs()->setCurrentIndex(1);
        m_taskPanel->grab().save(panelReview + "/batch-jobs-panel.png");
        m_taskPanel->tabs()->setCurrentIndex(2);
        m_taskPanel->grab().save(panelReview + "/3d-models-panel.png");
        toggleGenerationPanel(false);
        toggleGenerationPanel(true);
    }
    m_historyPanel->tabs()->setCurrentIndex(0);
    toggleGenerationPanel(true);
    const bool savedGlass = m_canvasWidget->isGlassEnabled();
    struct RestoreStyle {
        UI::CanvasWidget *canvas;
        bool enabled;
        ~RestoreStyle() { canvas->setGlassEnabled(enabled); }
    } restore{m_canvasWidget, savedGlass};
    if (QCoreApplication::arguments().contains("--text-input-only"))
        return verifyNativeTextInput(error);
    if (!verifyNativeGlass(error))
        return false;
    QElapsedTimer settingsTimer;
    settingsTimer.start();
    UI::SettingsDialog preferences(this);
    if (qEnvironmentVariableIsSet("PM_RESIZE_BENCHMARK"))
        std::cout << "Preferences construction: " << settingsTimer.nsecsElapsed() / 1000000.0 << " ms\n";
    if (!verifyNativePreferences(error, preferences))
        return false;
    UI::CatalogModal catalog(this);
    UI::PromptLibraryDialog library(QString(), [](QString) {}, this);
    if (!verifyNativeCatalog(error, catalog, library))
        return false;
    if (!verifyNativeClipboard(error))
        return false;
    std::shared_ptr<Canvas::NodeEntity> restored;
    if (!verifyNativeEditorWorkspace(error, restored))
        return false;
    if (!verifyNativeDesign(error, preferences, catalog, library, restored))
        return false;
    if (!verifyNativeAutosave(error, preferences, restored))
        return false;
    return true;
}

} // namespace App
