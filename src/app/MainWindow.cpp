#include "ShortcutCatalog.h"
#include "ShortcutRegistry.h"
#include "services/StoragePaths.h"
#include "services/ImageToText.h"
#include "MainWindow.h"
#include "WindowPlacementShortcuts.h"
#include "MainWindowUiTypes.h"
#include "ClipboardHub.h"
#include "clipboardhub/DownloadSorter.h"
#include "clipboardhub/DownloadSortStore.h"
#include "clipboardhub/DownloadSortNotice.h"
#include "clipboardhub/ExplorerMoveHotkey.h"
#include "../services/ClipboardHistory.h"
#include "ImageEditorSettingsDialog.h"
#include "../rendering/NodeUiRenderer.h"
#include "../canvas/EditorCanvasPaging.h"
#include "Application.h"
#include "ApiKeyDialog.h"
#include "SettingsDialog.h"
#include "HistoryModal.h"
#include "CatalogModal.h"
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
#include <QClipboard>
#include <QMimeData>
#include <QTimer>
#include <QVariantAnimation>
#include "../pixflow/capture/CaptureOverlayWidget.h"
#include "screenshot/ScreenshotProtocol.h"
#include "screenshot/ScreenshotSettings.h"
#include "TrayManager.h"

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

MainWindow::MainWindow(QWidget *parent, const QString &sessionPath, bool restoreExistingSession)
    : QMainWindow(parent) {
    m_startupDecisionPending = !restoreExistingSession;
    m_sessionPath = sessionPath;
    if (m_sessionPath.isEmpty()) {
        if (qApp->arguments().contains("--smoke-test")) {
            m_testSessionDirectory = std::make_unique<QTemporaryDir>();
            m_sessionPath = m_testSessionDirectory->filePath("session_autosave.pmpx");
        } else {
            m_sessionPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                            "/PromptModifier2/Autosave/session_autosave.pmpx";
        }
    }
    setWindowTitle("PromptModifier2 - GPU Infinite Canvas");
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowMinMaxButtonsHint | Qt::WindowSystemMenuHint);
    resize(1400, 900);
    setMinimumSize(1024, 768);

    QIcon appIcon;
    appIcon.addFile(":/icons/icon.png");
    appIcon.addFile(":/icons/icon.ico");
    setWindowIcon(appIcon);

    qApp->installEventFilter(this);

    setupUI();
    createMenus();
    UI::ShortcutRegistry::instance().install();
    UI::registerPixFlowShortcutCatalog();
    {
        QuickCanvas::CaptureOverlayWidget shortcutCatalog(this);
    }
    UI::ShortcutRegistry::instance().discover(this);
    UI::ShortcutRegistry::instance().add("app.favorites", "Общие", "Quick Favorites", {QKeySequence("Q")});
    applyDarkTheme();

    m_clipboardHistory = new Services::ClipboardHistory(
        m_testSessionDirectory ? m_testSessionDirectory->filePath("ClipboardHub") : QString(),
        !m_testSessionDirectory, this);
    auto sortStorage = ClipboardHubTool::DownloadSort::storageDirectory();
    if (m_testSessionDirectory) {
        sortStorage = m_testSessionDirectory->filePath("DownloadSorter");
        const auto isolatedRoot = m_testSessionDirectory->filePath("Downloads");
        QString error;
        auto state = ClipboardHubTool::DownloadSort::load(sortStorage, &error);
        state["root"] = isolatedRoot;
        QDir().mkpath(isolatedRoot);
        ClipboardHubTool::DownloadSort::save(sortStorage, state, &error);
    }
    m_downloadSorter = new ClipboardHubTool::DownloadSorter(sortStorage, this);
    if (!qApp->arguments().contains("--smoke-test"))
        ClipboardHubTool::installExplorerMoveHotkey(m_downloadSorter, [sorter = m_downloadSorter](const QString& folder) {
            sorter->moveLastTo(folder);
        });
    connect(m_downloadSorter, &ClipboardHubTool::DownloadSorter::movedByExplorer, this,
            [this](const QString& path, const QString& error) {
        const auto message = path.isEmpty() ? error : "Перемещён файл " + QFileInfo(path).fileName();
        m_downloadSortNotice = ClipboardHubTool::showDownloadSortNotice(message, path, m_downloadSortNotice);
    });
    connect(m_downloadSorter, &ClipboardHubTool::DownloadSorter::moved, this, [this](const QString& path, int count) {
        const QFileInfo file(path);
        const auto message = count == 1 ? QString("%1 → %2").arg(file.fileName(), file.dir().dirName())
            : QString("Перемещено файлов: %1\nПоследний: %2").arg(count).arg(file.fileName());
        m_downloadSortNotice = ClipboardHubTool::showDownloadSortNotice(message, path, m_downloadSortNotice);
    });

    // Initialize System Tray Manager
    m_trayManager = std::make_unique<TrayManager>(this);
    connect(m_trayManager.get(), &TrayManager::clipboardHubRequested, this, &MainWindow::showClipboardHub);
    connect(m_trayManager.get(), &TrayManager::screenCaptureRequested, this,
            &MainWindow::startRegionScreenshot);
    connect(m_trayManager.get(), &TrayManager::newTabRequested, this, &MainWindow::onTabAdded);
    connect(m_trayManager.get(), &TrayManager::openSettingsRequested, this, [this]() {
        auto *dlg = new UI::SettingsDialog(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        connect(dlg, &UI::SettingsDialog::preferencesChanged, this, [this]() {
            if (m_trayManager)
                m_trayManager->loadSettings();
            reloadAutosaveSettings();
        });
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });
    connect(m_trayManager.get(), &TrayManager::clearCanvasRequested, this, &MainWindow::onClearCanvas);
    connect(m_trayManager.get(), &TrayManager::saveAndExitRequested, this, [this]() {
        if (saveSession())
            QApplication::quit();
        else
            QMessageBox::warning(this, "Session save failed", m_sessionError);
    });

    // Spawn starter AI node graph (TextInput -> ImageOutput)
    auto &scene = m_canvasWidget->getScene();
    auto nodeText =
        Canvas::NodeFactory::createTextInputNode(scene.generateId(), -360.0f, -180.0f);
    auto nodeOutput = Canvas::NodeFactory::createImageOutputNode(scene.generateId(), 100.0f, -220.0f);

    scene.addEntity(nodeText);
    scene.addEntity(nodeOutput);

    // Connect spline wires
    scene.addConnection(nodeText->getId(), "out_text", nodeOutput->getId(), "in_prompt",
                        Canvas::PortDataType::Text);

    // Initialize default tab state
    m_tabStates["tab_main"] = TabState{
        "tab_main", "Default Canvas", "",
        Serialization::SceneSerializer::serializeToByteArray(scene, m_canvasWidget->getCamera()), false};

    if (restoreExistingSession)
        restoreSession();
    // All regular exit paths also save, including QApplication::quit from menus.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { saveSession(); });
    connect(&m_autosaveTimer, &QTimer::timeout, this, &MainWindow::onAutosaveTick);
    if (!m_startupDecisionPending)
        reloadAutosaveSettings();

    auto &shortcuts = UI::ShortcutRegistry::instance();
    shortcuts.add(
        "global.clipboard", "Windows", "Clipboard HUB", {QKeySequence("Alt+Shift+V")}, this,
        [this] { showClipboardHub(); }, true);
    // PromptModifierScreenshot.exe owns the capture hotkey (one RegisterHotKey per combination);
    // it is started here and told to re-read the shared bindings whenever they change.
    const bool screenshotTool = !m_testSessionDirectory && ScreenshotTool::available();
    shortcuts.add(
        "global.capture", "Windows", "Скриншот области", {QKeySequence("Ctrl+Print")}, this,
        [this] { startRegionScreenshot(); }, !screenshotTool);
    shortcuts.add(
        ScreenshotTool::Settings::ScreenCommandId, "Windows", "Скриншот экрана",
        {QKeySequence("Ctrl+Shift+Print")}, this, [this] { startFullScreenshot(); }, !screenshotTool);
    if (screenshotTool) {
        if (!qApp->arguments().contains("--smoke-test"))
            ScreenshotTool::launch({ScreenshotTool::ArgumentBackground});
        connect(&shortcuts, &UI::ShortcutRegistry::changed, this,
                [] { ScreenshotTool::sendToRunning(ScreenshotTool::CommandReloadHotkeys); });
    }
    updateStatusInfo();
    new UI::WindowPlacementShortcuts(this,[this](int direction){stepWindowPlacement(direction);});
}

MainWindow::~MainWindow() {
    if (m_downloadSortNotice) m_downloadSortNotice->close();
    delete m_regionCapture.data();
    delete m_clipboardHub.data();
    delete m_captureClipboardHub.data();
    delete m_downloadSorter;
#ifdef _WIN32
    if (m_clipboardHotkeyRegistered)
        UnregisterHotKey(reinterpret_cast<HWND>(winId()), ClipboardHotkeyId);
    if (m_captureHotkeyRegistered)
        UnregisterHotKey(reinterpret_cast<HWND>(winId()), CaptureHotkeyId);
#endif
}

void MainWindow::showClipboardHub() {
    if (!m_clipboardHub) {
        m_clipboardHub = new UI::ClipboardHub(m_clipboardHistory, m_downloadSorter);
        m_clipboardHub->onSendToCanvas = [this](const QString &path) {
            m_canvasWidget->importImageFiles({path}, m_canvasWidget->getCamera().getPosition());
        };
    }
    if (m_clipboardHub->isMinimized())
        m_clipboardHub->showNormal();
    else
        m_clipboardHub->show();
    m_clipboardHub->raise();
    m_clipboardHub->activateWindow();
}

void MainWindow::configureCaptureClipboard(QuickCanvas::CaptureOverlayWidget *capture) {
    connect(capture, &QuickCanvas::CaptureOverlayWidget::clipboardHistoryRequested, this,
            [this, capture](const QImage &image) {
                QMimeData data;
                data.setImageData(image);
                const bool saved = m_clipboardHistory->ingest(&data);
                capture->reportHistoryResult(saved, m_clipboardHistory->error());
            });
    connect(capture, &QuickCanvas::CaptureOverlayWidget::clipboardHubRequested, this, [this, capture] {
        if (!m_captureClipboardHub) {
            m_captureClipboardHub = new UI::ClipboardHub(m_clipboardHistory);
            m_captureClipboardHub->setObjectName("captureClipboardHubWindow");
        }
        if (m_captureClipboardHub->isMinimized() || m_captureClipboardHub->isMaximized())
            m_captureClipboardHub->showNormal();
        m_captureClipboardHub->setCompactMode(true, false);
        m_captureClipboardHub->resize(420, 540);
        m_captureClipboardHub->setAlwaysOnTop(true, false);
        capture->attachClipboardHub(m_captureClipboardHub);
    });
}

void MainWindow::restoreCaptureWindows() {
    for (const auto &widget : m_captureHiddenWindows)
        if (widget)
            widget->show();
    m_captureHiddenWindows.clear();
    m_regionCaptureInProgress = false;
}

void MainWindow::startRegionScreenshot() {
    // Test sessions keep the in-process overlay so smoke tests stay self-contained.
    if (!m_testSessionDirectory && ScreenshotTool::launch({ScreenshotTool::ArgumentCapture}))
        return;
    startInProcessScreenshot();
}

void MainWindow::startFullScreenshot() {
    if (!m_testSessionDirectory && ScreenshotTool::launch({ScreenshotTool::ArgumentCaptureScreen}))
        return;
    // Fallback without the tool: grab after the key press settles, save and tell the user.
    QTimer::singleShot(200, this, [this] {
        const QString path = ScreenshotTool::Settings::save(ScreenshotTool::Settings::grabScreens());
        if (path.isEmpty()) {
            Services::Notifications::post("Не удалось сохранить снимок экрана", "error", {}, true);
            return;
        }
        Services::Notifications::fileSaved(path, "Снимок экрана сохранён");
        if (m_trayManager)
            m_trayManager->showMessage("Prompt Modifier", "Снимок экрана сохранён: " + QFileInfo(path).fileName(),
                                       QSystemTrayIcon::Information, 3000);
    });
}

namespace {
// Tells the screenshot tool when the user (not the tool) closes the HUB window, so its toggle goes to "off".
class HubHideNotifier final : public QObject {
  public:
    using QObject::QObject;

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Hide) {
            if (watched->property("hiddenByTool").toBool())
                watched->setProperty("hiddenByTool", false);
            else
                ScreenshotTool::sendToRunning(ScreenshotTool::CommandHubClosed);
        }
        return false;
    }
};
} // namespace

void MainWindow::hideCaptureClipboardHub() {
    if (m_captureClipboardHub && m_captureClipboardHub->isVisible()) {
        m_captureClipboardHub->setProperty("hiddenByTool", true);
        m_captureClipboardHub->hide();
    }
}

void MainWindow::showCaptureClipboardHub(const QRect &area) {
    if (!m_captureClipboardHub) {
        m_captureClipboardHub = new UI::ClipboardHub(m_clipboardHistory);
        m_captureClipboardHub->setObjectName("captureClipboardHubWindow");
        m_captureClipboardHub->installEventFilter(new HubHideNotifier(m_captureClipboardHub));
    }
    const bool wasVisible = m_captureClipboardHub->isVisible();
    if (m_captureClipboardHub->isMinimized() || m_captureClipboardHub->isMaximized())
        m_captureClipboardHub->showNormal();
    m_captureClipboardHub->setCompactMode(true, false);
    m_captureClipboardHub->resize(420, 540);
    m_captureClipboardHub->setAlwaysOnTop(true, false);
    // The tool already chose the spot right next to the selection frame.
    if (area.isValid())
        m_captureClipboardHub->setGeometry(area);
    else if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect available = screen->availableGeometry();
        m_captureClipboardHub->move(available.right() - 420 - 24, available.center().y() - 270);
    }
    // Appears like the capture panels: a short fade-in at the new place.
    if (!wasVisible) {
        m_captureClipboardHub->setWindowOpacity(0);
        auto *fade = new QVariantAnimation(m_captureClipboardHub);
        fade->setDuration(180);
        fade->setStartValue(0.0);
        fade->setEndValue(1.0);
        connect(fade, &QVariantAnimation::valueChanged, m_captureClipboardHub,
                [hub = m_captureClipboardHub.data()](const QVariant &value) { hub->setWindowOpacity(value.toReal()); });
        connect(fade, &QVariantAnimation::finished, fade, &QObject::deleteLater);
        fade->start();
    }
    m_captureClipboardHub->show();
    m_captureClipboardHub->raise();
#ifdef _WIN32
    // The capture overlay is a full-desktop topmost window: put the HUB above it in the topmost band.
    SetWindowPos(reinterpret_cast<HWND>(m_captureClipboardHub->winId()), HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
#endif
}

QString MainWindow::addImageToClipboardHistory(const QImage &image) {
    QMimeData mime;
    mime.setImageData(image);
    return m_clipboardHistory->ingest(&mime) ? QString() : m_clipboardHistory->error();
}

void MainWindow::recognizeScreenshotText(const QImage &image) {
    Services::Notifications::post("Распознаём текст на снимке…", "info");
    Services::ImageToText::recognize(image, [this](bool ok, const QString &text) {
        if (ok) {
            QApplication::clipboard()->setText(text);
            Services::Notifications::post("Текст распознан и скопирован в буфер обмена", "success", {}, true);
            statusBar()->showMessage("Текст со снимка скопирован в буфер обмена.", 5000);
            // The model's answer arrives while the window may be in the background: also tell the tray.
            if (m_trayManager)
                m_trayManager->showMessage("Prompt Modifier", "Ответ получен: текст распознан и скопирован в буфер обмена",
                                           QSystemTrayIcon::Information, 3000);
        } else {
            Services::Notifications::post("Не удалось распознать текст: " + text, "error", {}, true);
            if (m_trayManager)
                m_trayManager->showMessage("Prompt Modifier", "Не удалось распознать текст: " + text,
                                           QSystemTrayIcon::Warning, 5000);
        }
    });
}

void MainWindow::startInProcessScreenshot() {
    if (m_regionCaptureInProgress)
        return;
    // An editor capture uses the same selection overlay; never stack two.
    for (auto *widget : QApplication::topLevelWidgets())
        if (qobject_cast<QuickCanvas::CaptureOverlayWidget *>(widget) && widget->isVisible())
            return;
    if (!m_regionCapture) {
        m_regionCapture = new QuickCanvas::CaptureOverlayWidget();
        m_regionCapture->setObjectName("headerRegionCapture");
        configureCaptureClipboard(m_regionCapture);
        connect(m_regionCapture, &QuickCanvas::CaptureOverlayWidget::captureCancelled, this,
                &MainWindow::restoreCaptureWindows);
        connect(m_regionCapture, &QuickCanvas::CaptureOverlayWidget::regionCopied, this,
                [this](const QImage &image) {
                    // Copy keeps the application visibility and activation unchanged.
                    m_regionCaptureInProgress = false;
                    m_captureHiddenWindows.clear();
                    addCapturedImage(image, false);
                });
        connect(m_regionCapture, &QuickCanvas::CaptureOverlayWidget::regionCaptured, this,
                [this](const QImage &image) {
                    restoreCaptureWindows();
                    if (addCapturedImage(image)) {
                        if (isMinimized())
                            showNormal();
                        else
                            show();
                        raise();
                        activateWindow();
#ifdef _WIN32
                        SetForegroundWindow(reinterpret_cast<HWND>(winId()));
#endif
                    }
                });
        connect(m_regionCapture, &QuickCanvas::CaptureOverlayWidget::imageToTextRequested, this,
                [this](const QImage &image) {
                    // Like Copy: the app keeps its visibility while the model reads the picture.
                    m_regionCaptureInProgress = false;
                    m_captureHiddenWindows.clear();
                    recognizeScreenshotText(image);
                });
        connect(m_regionCapture, &QuickCanvas::CaptureOverlayWidget::regionSaved, this,
                [this](const QImage &image) {
                    // Like Copy: only the file is written, the application keeps its visibility.
                    m_regionCaptureInProgress = false;
                    m_captureHiddenWindows.clear();
                    const QString path = ScreenshotTool::Settings::save(image);
                    if (path.isEmpty()) {
                        Services::Notifications::post("Не удалось сохранить скриншот", "error", {}, true);
                        return;
                    }
                    Services::Notifications::fileSaved(path, "Скриншот сохранён");
                    if (m_trayManager)
                        m_trayManager->showMessage("Prompt Modifier", "Скриншот сохранён: " + QFileInfo(path).fileName(),
                                                   QSystemTrayIcon::Information, 3000);
                });
        m_regionCapture->setImageToTextEnabled(true);
        m_regionCapture->setSaveEnabled(true);
    }
    m_regionCaptureInProgress = true;
    m_captureHiddenWindows.clear();
    // Capture the desktop as it is, including visible Prompt Modifier windows.
    const auto request = ++m_captureRequestCounter;
    QTimer::singleShot(200, this, [this, request] {
        if (request == m_captureRequestCounter && m_regionCaptureInProgress && m_regionCapture)
            m_regionCapture->startCapture();
    });
}

bool MainWindow::addCapturedImage(const QImage &image, bool insertOnCanvas) {
    if (image.isNull())
        return false;
    // Copy completion has already published the image in the capture overlay.
    if (insertOnCanvas)
        QApplication::clipboard()->setImage(image);
    const QString folder =
        m_testSessionDirectory
            ? m_testSessionDirectory->filePath("Screenshots")
            : ScreenshotTool::Settings::folder();
    const QString path =
        folder + "/" + Services::StoragePaths::stampedName("Screenshot", "png");
    QSaveFile file(path);
    if (folder.isEmpty() || !QDir().mkpath(folder) || !file.open(QIODevice::WriteOnly) ||
        !image.save(&file, "PNG") || !file.commit()) {
        statusBar()->showMessage("Не удалось сохранить скриншот. Изображение скопировано в буфер обмена.",
                                 10000);
        return false;
    }
    Services::Notifications::fileSaved(path, "Скриншот сохранён и скопирован в буфер обмена");
    if (m_trayManager)
        m_trayManager->showMessage("Prompt Modifier", "Скриншот сохранён и скопирован в буфер обмена",
                                   QSystemTrayIcon::Information, 3000);
    if (!insertOnCanvas)
        return true;
    auto &scene = m_canvasWidget->getScene();
    auto &camera = m_canvasWidget->getCamera();
    const auto center = camera.screenToWorld(m_canvasWidget->width() * 0.5f, m_canvasWidget->height() * 0.5f,
                                             m_canvasWidget->width(), m_canvasWidget->height());
    auto node = Canvas::NodeFactory::createImageViewerNode(scene.generateId(), center.x - 160, center.y - 130,
                                                           path.toStdString());
    node->setTitle("Скриншот области");
    scene.clearSelection();
    node->setSelected(true);
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> nodes{node};
    m_canvasWidget->getCommandHistory().executeCommand(
        std::make_unique<Commands::AddEntitiesCommand>(&scene, std::move(nodes)));
    m_canvasWidget->update();
    updateStatusInfo();
    statusBar()->showMessage("Скриншот добавлен в Image Viewer и скопирован в буфер обмена.", 5000);
    return true;
}

} // namespace App
