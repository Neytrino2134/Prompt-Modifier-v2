#include "GenerationPanels.h"
#include "NotificationCenter.h"
#include "ToolPanelSurface.h"
#include "UnifiedMenuStyle.h"
#include "ShortcutRegistry.h"
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
#include "NodePieMenu.h"
#include "ImageEditorModal.h"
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
#include <QCursor>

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

void MainWindow::setupCanvasDocks() { // 3. Bottom Node Dock (Floating center bottom)
    m_canvasWidget->applyGlassSurface(m_leftToolsPanel);
    m_canvasWidget->applyGlassSurface(m_viewControlsBar, 10.0f);
    m_bottomNodeDock = new UI::BottomNodeDock(m_canvasWidget);
    m_canvasWidget->applyGlassSurface(m_bottomNodeDock->getMainDockWidget());
    m_canvasWidget->applyGlassSurface(m_bottomNodeDock->getTopPillWidget(), 10.0f);
    connect(m_bottomNodeDock, &UI::BottomNodeDock::dockToggled, this, &MainWindow::repositionOverlayPanels);
    UI::ToolbarStyle::onChanged = [guard = QPointer<MainWindow>(this)] { if (guard) guard->repositionOverlayPanels(); }; // settings: panel style / auto-hide
    connect(m_bottomNodeDock, &UI::BottomNodeDock::saveRequested, this, &MainWindow::onSaveProject);
    connect(m_bottomNodeDock, &UI::BottomNodeDock::saveCanvasRequested, this, &MainWindow::onSaveCanvas);
    connect(m_bottomNodeDock, &UI::BottomNodeDock::loadRequested, this, &MainWindow::onOpenProject);
    connect(m_bottomNodeDock, &UI::BottomNodeDock::spawnNodeRequested, this, [this](Canvas::NodeKind kind) {
        float w = static_cast<float>(m_canvasWidget->width());
        float h = static_cast<float>(m_canvasWidget->height());
        Canvas::Point2D centerWorld = m_canvasWidget->getCamera().screenToWorld(w * 0.5f, h / 3.0f, w, h);
        m_canvasWidget->spawnNode(kind, centerWorld);
    });

    m_quickSearchOverlay = new UI::QuickSearchOverlay(this);
    connect(m_quickSearchOverlay, &UI::QuickSearchOverlay::nodeSelected, this,
            [this](Canvas::NodeKind kind, const Canvas::Point2D &worldPos) {
                if (static_cast<int>(kind) == UI::kNodelessTextKind) {
                    m_canvasWidget->createTextFrame(QString(), Canvas::Rect{worldPos.x, worldPos.y, 280.f, 140.f});
                    m_appHeader->showToast("Text frame placed", "success");
                    return;
                }
                m_canvasWidget->spawnNode(kind, worldPos);
                m_appHeader->showToast("Spawned node via Quick Search", "success");
            });

    connect(m_canvasWidget, &UI::CanvasWidget::quickSearchRequested, this,
            [this](const QPoint &screenPos, const Canvas::Point2D &worldPos) {
                m_quickSearchOverlay->showAt(screenPos, worldPos);
            });

    auto *nodePieMenu = new UI::NodePieMenu(this);
    connect(nodePieMenu, &UI::NodePieMenu::nodeChosen, this,
            [this](Canvas::NodeKind kind, const Canvas::Point2D &worldPos) { m_canvasWidget->spawnNode(kind, worldPos); });
    connect(m_canvasWidget, &UI::CanvasWidget::nodePieMenuRequested, this,
            [nodePieMenu](const QPoint &screenPos, const Canvas::Point2D &worldPos) { nodePieMenu->showAt(screenPos, worldPos); });

    connect(m_bottomNodeDock, &UI::BottomNodeDock::openSearchRequested, this, [this]() {
        const QPoint cursorScreen = QCursor::pos();
        float w = static_cast<float>(m_canvasWidget->width());
        float h = static_cast<float>(m_canvasWidget->height());
        // Opened from the dock: the node lands at the canvas centre (upper third), like a dock node button.
        const Canvas::Point2D cursorWorld = m_canvasWidget->getCamera().screenToWorld(w * 0.5f, h / 3.0f, w, h);
        m_quickSearchOverlay->showAt(m_canvasWidget->mapToGlobal(QPoint(int(w * 0.5f), int(h / 3.0f))), cursorWorld);
    });

    // 4. Bottom Media Dock (Floating bottom right - hidden by default)
    m_bottomMediaDock = new UI::BottomMediaDock(m_canvasWidget);m_canvasWidget->applyGlassSurface(m_bottomMediaDock,12);connect(m_bottomMediaDock,&UI::BottomMediaDock::mediaLoaded,this,&MainWindow::repositionOverlayPanels);
    m_bottomMediaDock->hide();
    connect(m_appHeader,&UI::AppHeader::mediaPanelToggleRequested,this,[this]{
        m_bottomMediaDock->setVisible(!m_bottomMediaDock->isVisible());
        repositionOverlayPanels();
    });

    // 5. Debug Console (movable modal logs dialog)
    m_debugConsolePanel = new UI::DebugConsolePanel(this);
    m_debugConsolePanel->hide();

    connect(m_bottomNodeDock, &UI::BottomNodeDock::openCatalogRequested, this, &MainWindow::toggleCatalog);
    auto *catalogAction = new QAction("Show / Hide Catalog", this);
    catalogAction->setObjectName("toggleCatalogAction");
    catalogAction->setShortcut(QKeySequence("Ctrl+Space"));
    addAction(catalogAction);
    connect(catalogAction, &QAction::triggered, this, &MainWindow::toggleCatalog);
    UI::ShortcutRegistry::instance().bind(catalogAction, "app.catalog", "Общие");

    connect(m_bottomNodeDock, &UI::BottomNodeDock::openHistoryRequested, this,
            [this] { toggleGenerationPanel(true); });
    connect(m_bottomNodeDock, &UI::BottomNodeDock::openQueueRequested, this,
            [this] { toggleGenerationPanel(false); });

    connect(m_bottomNodeDock, &UI::BottomNodeDock::runPipelineRequested, this, [this]() {
        m_canvasWidget->finishInNodeTextEdit();
        m_appHeader->startExecutionTimer();
        m_appHeader->setSystemStatus("Running Pipeline...", true);
        m_appHeader->showToast("Executing Canvas Graph Pipeline...", "info");

        Services::GraphExecutionEngine::instance().executeGraph(
            m_canvasWidget->getScene(),
            [this](bool success, const QString &msg) {
                m_appHeader->stopExecutionTimer();
                m_appHeader->setSystemStatus(success ? "Ready" : "Error", false);
                m_appHeader->showToast(msg, success ? "success" : "error");
                updateStatusInfo();
            },
            m_activeTabId);
    });

    // Status bar setup (hidden for modern floating canvas HUD)
    QStatusBar *sbar = statusBar();
    sbar->hide();

    // 5. Canvas Status HUD (Floating bottom-right indicator)
}

} // namespace App
