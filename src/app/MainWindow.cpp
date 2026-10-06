#include "MainWindow.h"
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

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("PromptModifier2 - GPU Infinite Canvas");
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowMinMaxButtonsHint | Qt::WindowSystemMenuHint);
    resize(1400, 900);
    setMinimumSize(1020, 720);

    QIcon appIcon;
    appIcon.addFile(":/icons/icon.png");
    appIcon.addFile(":/icons/icon.ico");
    setWindowIcon(appIcon);

    qApp->installEventFilter(this);

    setupUI();
    createMenus();
    applyDarkTheme();

    // Initialize System Tray Manager
    m_trayManager = std::make_unique<TrayManager>(this);
    connect(m_trayManager.get(), &TrayManager::newTabRequested, this, &MainWindow::onTabAdded);
    connect(m_trayManager.get(), &TrayManager::openSettingsRequested, this, [this]() {
        auto *dlg = new UI::SettingsDialog(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        connect(dlg, &QDialog::accepted, this, [this]() {
            if (m_trayManager)
                m_trayManager->loadSettings();
        });
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });
    connect(m_trayManager.get(), &TrayManager::clearCanvasRequested, this, &MainWindow::onClearCanvas);
    connect(m_trayManager.get(), &TrayManager::saveAndExitRequested, this, [this]() {
        onAutosaveTick();
        QApplication::quit();
    });

    // Spawn starter AI node graph (TextInput -> ImageOutput)
    auto &scene = m_canvasWidget->getScene();
    auto nodeText =
        Canvas::NodeFactory::createTextInputNode(scene.generateId(), -360.0f, -180.0f,
                                                 "cyberpunk samurai with glowing katana, neon city rain "
                                                 "reflections, 8k resolution, cinematic lighting");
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

    // Autosave background timer (every 30 seconds)
    connect(&m_autosaveTimer, &QTimer::timeout, this, &MainWindow::onAutosaveTick);
    m_autosaveTimer.start(30000);

    updateStatusInfo();
}

} // namespace App
