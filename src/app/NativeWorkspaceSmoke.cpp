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
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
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
    if (QCoreApplication::arguments().contains("--glass-only"))
        return verifyNativeGlass(error);
    if (!m_canvasWidget->verifyUndoRedoInteractions(error))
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
    if (!m_taskPanel->isVisible() || m_historyPanel->isVisible() || m_taskPanel->tabs()->count() != 3)
        return fail("Task queue must open as a side panel with Queue, Batch and 3D tabs.");
    QMetaObject::invokeMethod(m_taskPanel, "switchPanelRequested");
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
    auto settleFrames = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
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
