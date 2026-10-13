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

bool MainWindow::verifyNativeAutosave(QString *error, UI::SettingsDialog &preferences,
                                      const std::shared_ptr<Canvas::NodeEntity> &restored) {
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    auto settleFrames = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
    const auto previewRoot = QCoreApplication::applicationDirPath();
    QImage fixture(128, 96, QImage::Format_RGB32);
    fixture.fill(QColor(28, 120, 160));
    const auto fixturePath = previewRoot + "/editor-preview-fixture.png";
    if (!fixture.save(fixturePath))
        return fail("Preview fixture write failed.");
    restored->setEditorInputImages(std::vector<std::string>(25, fixturePath.toStdString()));
    restored->setEditorInputImagesB({fixturePath.toStdString()});
    restored->setSequenceMode(true);
    restored->setSequenceFrameCount(64);
    restored->setEditorRangeEnd(64);
    restored->setEditorOutputImages(std::vector<std::string>(64, fixturePath.toStdString()));
    Canvas::EditorCanvasPaging::turn(*restored, false, 1);
    Canvas::EditorCanvasPaging::turn(*restored, true, 1);
    Rendering::NodeUiRenderer preview;
    if (!preview.renderNodeImage(*restored).save(previewRoot + "/editor-canvas-page2.png"))
        return fail("Editor canvas rendering failed.");
    restored->setProperty("editor_source_bank", "B");
    if (!preview.renderNodeImage(*restored).save(previewRoot + "/editor-canvas-source-b.png"))
        return fail("Editor B rendering failed.");
    if (!m_trayManager)
        return fail("TrayManager not initialized.");
    QIcon iconCheck(":/icons/icon.png");
    if (iconCheck.isNull())
        return fail("Application icon resource :/icons/icon.png missing.");
    QIcon trayCheck(":/icons/tray-icon.png");
    if (trayCheck.isNull())
        return fail("Tray icon resource :/icons/tray-icon.png missing.");
    // Exercise the real timer connection and a fresh MainWindow startup with the same
    // session file. Smoke tests use a temporary directory, never the user's session.
    QSettings timerSettings("PromptModifier2", "PromptModifierApp");
    struct RestoreInterval {
        QSettings &settings;
        bool existed;
        QVariant value;
        MainWindow *window;
        ~RestoreInterval() {
            if (existed)
                settings.setValue("autosave_interval_minutes", value);
            else
                settings.remove("autosave_interval_minutes");
            settings.sync();
            window->reloadAutosaveSettings();
        }
    } restoreInterval{timerSettings, timerSettings.contains("autosave_interval_minutes"),
                      timerSettings.value("autosave_interval_minutes"), this};
    timerSettings.setValue("autosave_interval_minutes", 3);
    reloadAutosaveSettings();
    if (m_autosaveTimer.interval() != 180000 || !m_autosaveTimer.isActive())
        return fail("Configured autosave interval does not control the timer.");
    auto *interval = preferences.findChild<QSlider *>("autosaveIntervalMinutes");
    if (!interval || interval->minimum() != 1 || interval->maximum() != 60)
        return fail("Autosave interval must be expressed in minutes.");
    onTabAdded();
    onTabRenamed(m_activeTabId, QString::fromUtf8("Сохранённый холст"));
    auto savedNode = Canvas::NodeFactory::createTextInputNode(m_canvasWidget->getScene().generateId(), 37, 91,
                                                              "Before timer");
    m_canvasWidget->getScene().addEntity(savedNode);
    m_canvasWidget->getCamera().setPosition(123, 456);
    m_canvasWidget->getCamera().setZoom(2.5f);
    m_projectPath = "saved-project.pmpx";
    m_tabStates[m_activeTabId].filePath = "saved-canvas.pmcx";
    savedNode->setContentText("Recovered by timer / текст");
    m_autosaveTimer.start(20);
    settleFrames(120);
    m_autosaveTimer.stop();
    QFile snapshot(m_sessionPath);
    if (!snapshot.open(QIODevice::ReadOnly) || !snapshot.readAll().contains("Recovered by timer"))
        return fail("Autosave timer did not write current state.");
    snapshot.close();
    {
        MainWindow restarted(nullptr, m_sessionPath);
        const auto recovered = std::dynamic_pointer_cast<Canvas::NodeEntity>(
            restarted.m_canvasWidget->getScene().getEntity(savedNode->getId()));
        const auto camera = restarted.m_canvasWidget->getCamera().getPosition();
        if (restarted.m_tabStates.size() != m_tabStates.size() || restarted.m_activeTabId != m_activeTabId ||
            restarted.m_projectPath != m_projectPath ||
            restarted.m_tabStates[m_activeTabId].filePath != "saved-canvas.pmcx" ||
            restarted.m_tabStates[m_activeTabId].name != m_tabStates[m_activeTabId].name || !recovered ||
            recovered->getContentText() != savedNode->getContentText() || camera.x != 123 ||
            camera.y != 456 || std::abs(restarted.m_canvasWidget->getCamera().getZoom() - 2.5f) > 0.001f)
            return fail("Fresh startup lost tabs, text, camera or document paths.");
    }
    QTemporaryDir damagedDirectory;
    const QString damagedPath = damagedDirectory.filePath("session.pmpx");
    QFile damaged(damagedPath);
    if (!damaged.open(QIODevice::WriteOnly) || damaged.write("broken snapshot") < 0)
        return fail("Cannot write damaged session fixture.");
    damaged.close();
    {
        MainWindow recovery(nullptr, damagedPath);
        if (QDir(damagedDirectory.path()).entryList({"session.pmpx.corrupt-*"}, QDir::Files).size() != 1 ||
            !recovery.saveSession())
            return fail("Damaged session was not preserved before replacement.");
    }
    return true;
}

} // namespace App
