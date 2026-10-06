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

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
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
        auto* dlg = new UI::SettingsDialog(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        connect(dlg, &QDialog::accepted, this, [this]() {
            if (m_trayManager) m_trayManager->loadSettings();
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
    auto& scene = m_canvasWidget->getScene();
    auto nodeText = Canvas::NodeFactory::createTextInputNode(scene.generateId(), -360.0f, -180.0f, "cyberpunk samurai with glowing katana, neon city rain reflections, 8k resolution, cinematic lighting");
    auto nodeOutput = Canvas::NodeFactory::createImageOutputNode(scene.generateId(), 100.0f, -220.0f);

    scene.addEntity(nodeText);
    scene.addEntity(nodeOutput);

    // Connect spline wires
    scene.addConnection(nodeText->getId(), "out_text", nodeOutput->getId(), "in_prompt", Canvas::PortDataType::Text);

    // Initialize default tab state
    m_tabStates["tab_main"] = TabState{
        "tab_main",
        "Default Canvas",
        "",
        Serialization::SceneSerializer::serializeToByteArray(scene, m_canvasWidget->getCamera()),
        false
    };

    // Autosave background timer (every 30 seconds)
    connect(&m_autosaveTimer, &QTimer::timeout, this, &MainWindow::onAutosaveTick);
    m_autosaveTimer.start(30000);

    updateStatusInfo();
}

void MainWindow::setupUI() {
    m_centralContainer = new QWidget(this);
    m_centralContainer->setObjectName("centralContainer");
    m_centralContainer->setAttribute(Qt::WA_StyledBackground, true);
    m_centralContainer->setStyleSheet(
        "#centralContainer {"
        "  background-color: #0b0f17;"
        "  border: 1px solid #28374d;"
        "  border-radius: 10px;"
        "}"
    );

    // 1. Direct3D 11 Infinite Canvas Widget
    m_canvasWidget = new UI::CanvasWidget(m_centralContainer);
    connect(m_canvasWidget,&UI::CanvasWidget::imageResultReady,this,&MainWindow::applyImageResult);
    connect(&Services::GenerationQueue::instance(),&Services::GenerationQueue::changed,this,[this]{restoreActiveGenerationState();m_canvasWidget->update();});
    connect(&Services::BatchImageService::instance(),&Services::BatchImageService::storageError,this,[this](const QString& message){statusBar()->showMessage(message,15000);if(m_appHeader)m_appHeader->showToast(message,"error");});
    connect(&Services::BatchImageService::instance(),&Services::BatchImageService::changed,this,[this]{restoreActiveGenerationState();m_canvasWidget->update();});
    connect(&Services::BatchImageService::instance(),&Services::BatchImageService::itemFinished,this,
        [this](const QString& id,int frame,const QString& path,const QString&) {
            if(path.isEmpty()) return;
            for(const auto& job:Services::BatchImageService::instance().jobs()) if(job.id==id) {
                applyImageResult(job.document,job.nodeId,frame,path,job.originToken);return;
            }
        });
    // 2. App Header (Solid Dark Slate Header across the top)
    m_appHeader = new UI::AppHeader(m_centralContainer);
    m_appHeader->setAttribute(Qt::WA_StyledBackground, true);

    // 3. Custom Collapsible Menu Bar (positioned right below AppHeader / TabsBar)
    m_customMenuBar = new QMenuBar(m_centralContainer);
    m_customMenuBar->setStyleSheet(
        "QMenuBar {"
        "  background-color: #111827;"
        "  color: #cbd5e1;"
        "  border-bottom: 1px solid #28374d;"
        "  padding: 2px 8px;"
        "  font-size: 12px;"
        "  font-weight: 500;"
        "}"
        "QMenuBar::item {"
        "  background: transparent;"
        "  padding: 4px 10px;"
        "  border-radius: 4px;"
        "  margin-right: 2px;"
        "}"
        "QMenuBar::item:selected {"
        "  background: rgba(255, 255, 255, 0.12);"
        "  color: #00d2ff;"
        "}"
        "QMenuBar::item:pressed {"
        "  background: #0284c7;"
        "  color: #ffffff;"
        "}"
        "QMenu {"
        "  background-color: #111827;"
        "  color: #e2e8f0;"
        "  border: 1px solid rgba(255, 255, 255, 0.15);"
        "  padding: 4px;"
        "  font-size: 12px;"
        "  border-radius: 8px;"
        "}"
        "QMenu::item {"
        "  padding: 6px 24px 6px 12px;"
        "  border-radius: 4px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "}"
        "QMenu::separator {"
        "  height: 1px;"
        "  background: rgba(255, 255, 255, 0.10);"
        "  margin: 4px 0px;"
        "}"
    );
    m_customMenuBar->hide(); // Hidden by default, toggled on Alt key

    setCentralWidget(m_centralContainer);

    // Setup initial Tab in TabsBar
    if (m_appHeader->getTabsBar()) {
        m_appHeader->getTabsBar()->setTabs({{"tab_main", "Default Canvas", false}}, "tab_main");
        connect(m_appHeader->getTabsBar(), &UI::TabsBar::tabAddRequested, this, &MainWindow::onTabAdded);
        connect(m_appHeader->getTabsBar(), &UI::TabsBar::tabCloseRequested, this, &MainWindow::onTabClosed);
        connect(m_appHeader->getTabsBar(), &UI::TabsBar::tabSwitched, this, &MainWindow::onTabSwitched);
        connect(m_appHeader->getTabsBar(), &UI::TabsBar::tabRenamed, this, &MainWindow::onTabRenamed);
    }

    // Connect AppHeader actions
    connect(m_appHeader, &UI::AppHeader::helpRequested, this, &MainWindow::onShowHelp);
    connect(m_appHeader, &UI::AppHeader::settingsRequested, this, [this]() {
        auto* dlg = new UI::SettingsDialog(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        connect(dlg, &QDialog::accepted, this, [this]() {
            if (m_trayManager) m_trayManager->loadSettings();
        });
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });
    connect(m_appHeader, &UI::AppHeader::historyRequested, this, [this]() {
        auto* dlg = new UI::HistoryModal(this);
        connect(dlg,&UI::HistoryModal::restoreToCanvasRequested,this,[this](const QString& path,const QString& prompt,const QJsonObject& recipe) {
            if(!QFile::exists(path)) {m_appHeader->showToast("History image file is missing","error");return;}
            const auto center=m_canvasWidget->getCamera().getPosition();
            auto node=Canvas::NodeFactory::createImageEditorNode(m_canvasWidget->getScene().generateId(),center.x,center.y);
            node->setImagePathA(path.toStdString());node->setEditorInputImages({path.toStdString()});node->setContentText(prompt.toStdString());
            Services::restoreImageRecipe(*node,recipe);
            m_canvasWidget->getCommandHistory().executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_canvasWidget->getScene(),std::vector<std::shared_ptr<Canvas::CanvasEntity>>{node}));m_canvasWidget->update();
        });
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });
    connect(m_appHeader, &UI::AppHeader::taskQueueRequested, this, [this]() {
        auto* dlg = new UI::TaskQueueModal(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });
    connect(m_appHeader, &UI::AppHeader::clearCacheRequested, this, [this]() {
        m_canvasWidget->getScene().clear();
        m_appHeader->showToast("Image cache cleared", "success");
    });
    connect(m_appHeader, &UI::AppHeader::batchModeToggled, this, [this](bool isBatch) {
        m_appHeader->showToast(isBatch ? "Switched to Batch API Mode (-50% Cost)" : "Switched to Realtime Direct Mode", "info");
    });
    connect(m_appHeader, &UI::AppHeader::statusLineToggleRequested, this, [this](bool) {
        repositionOverlayPanels();
    });
    connect(m_appHeader, &UI::AppHeader::mainMenuToggleRequested, this, [this](bool isVisible) {
        if (m_customMenuBar) {
            m_customMenuBar->setVisible(isVisible);
            repositionOverlayPanels();
        }
    });
    connect(m_appHeader, &UI::AppHeader::fullscreenToggled, this, &MainWindow::toggleFullScreenMode);
    connect(m_appHeader, &UI::AppHeader::alwaysOnTopToggled, this, [this](bool onTop) {
        setWindowFlag(Qt::WindowStaysOnTopHint, onTop);
        show();
    });
    connect(m_appHeader, &UI::AppHeader::minimizeRequested, this, [this]() {
        if (m_trayManager && (m_trayManager->settings().minimizeAction == MinimizeAction::Tray ||
                              m_trayManager->settings().minimizeToTrayOnMinimize)) {
            hide();
        } else {
            showMinimized();
        }
    });
    connect(m_appHeader, &UI::AppHeader::maximizeRequested, this, [this]() {
        if (isMaximized()) showNormal();
        else showMaximized();
    });
    connect(m_appHeader, &UI::AppHeader::closeRequested, this, &QWidget::close);
    connect(m_appHeader, &UI::AppHeader::homeRequested, this, [this]() {
        UI::WelcomeScreenDialog dlg(this);
        if (dlg.exec() == QDialog::Accepted && dlg.isTemplateSelected()) {
            auto tmpl = dlg.getSelectedTemplate();
            auto& scene = m_canvasWidget->getScene();
            scene.clear();
            if (tmpl == UI::QuickTemplate::CyberpunkScene) {
                auto tNode = Canvas::NodeFactory::createTextInputNode(scene.generateId(), -460.0f, -80.0f, "cyberpunk samurai with glowing katana, neon city rain reflections, 8k resolution");
                auto eNode = Canvas::NodeFactory::createImageEditorNode(scene.generateId(), -120.0f, -170.0f);
                auto oNode = Canvas::NodeFactory::createImageOutputNode(scene.generateId(), 320.0f, -140.0f);
                scene.addEntity(tNode); scene.addEntity(eNode); scene.addEntity(oNode);
                scene.addConnection(tNode->getId(), "out_text", eNode->getId(), "in_prompt", Canvas::PortDataType::Text);
                scene.addConnection(eNode->getId(), "out_image", oNode->getId(), "in_ref_image", Canvas::PortDataType::Image);
            } else if (tmpl == UI::QuickTemplate::CharacterConceptSheet) {
                auto cNode = Canvas::NodeFactory::createCharacterCardNode(scene.generateId(), -460.0f, -100.0f);
                auto aNode = Canvas::NodeFactory::createCharacterAnalyzerNode(scene.generateId(), -120.0f, -100.0f);
                auto gNode = Canvas::NodeFactory::createCharacterGeneratorNode(scene.generateId(), 240.0f, -100.0f);
                scene.addEntity(cNode); scene.addEntity(aNode); scene.addEntity(gNode);
                scene.addConnection(cNode->getId(), "out_char_data", aNode->getId(), "in_char_data", Canvas::PortDataType::Text);
                scene.addConnection(aNode->getId(), "out_char_data", gNode->getId(), "in_char_data", Canvas::PortDataType::Text);
            } else if (tmpl == UI::QuickTemplate::ImageInpaintingWorkflow) {
                auto inNode = Canvas::NodeFactory::createImageInputNode(scene.generateId(), -460.0f, -100.0f);
                auto edNode = Canvas::NodeFactory::createImageEditorNode(scene.generateId(), -120.0f, -170.0f);
                auto outNode = Canvas::NodeFactory::createImageOutputNode(scene.generateId(), 320.0f, -140.0f);
                scene.addEntity(inNode); scene.addEntity(edNode); scene.addEntity(outNode);
                scene.addConnection(inNode->getId(), "out_image", edNode->getId(), "in_base_image", Canvas::PortDataType::Image);
                scene.addConnection(edNode->getId(), "out_image", outNode->getId(), "in_ref_image", Canvas::PortDataType::Image);
            } else {
                auto pNode = Canvas::NodeFactory::createPromptProcessorNode(scene.generateId(), -460.0f, -100.0f);
                auto sNode = Canvas::NodeFactory::createImageSequenceGeneratorNode(scene.generateId(), -120.0f, -120.0f);
                auto vNode = Canvas::NodeFactory::createVideoOutputNode(scene.generateId(), 260.0f, -120.0f);
                scene.addEntity(pNode); scene.addEntity(sNode); scene.addEntity(vNode);
                scene.addConnection(pNode->getId(), "out_enhanced_prompt", sNode->getId(), "in_base_prompt", Canvas::PortDataType::Text);
                scene.addConnection(sNode->getId(), "out_sequence", vNode->getId(), "in_video_prompt", Canvas::PortDataType::Text);
            }
            onFrameAll();
            m_appHeader->showToast("Template loaded into canvas!", "success");
        }
    });
    connect(m_appHeader, &UI::AppHeader::resetCanvasRequested, this, &MainWindow::onResetZoom);
    connect(m_appHeader, &UI::AppHeader::clearCanvasRequested, this, &MainWindow::onClearCanvas);
    connect(m_appHeader, &UI::AppHeader::pollBatchRequested, this, [this]() {
        m_appHeader->showToast("Polling server for batch results...", "info");
    });
    connect(m_appHeader, &UI::AppHeader::debugConsoleRequested, this, [this]() {
        if (m_debugConsolePanel) {
            m_debugConsolePanel->toggleVisible();
            repositionOverlayPanels();
        }
    });

    auto* appInstance = qobject_cast<App::Application*>(qApp);
    if (appInstance) {
        connect(appInstance, &App::Application::fontChanged, this, [this](const QString&, float) {
            if (m_canvasWidget) {
                m_canvasWidget->refreshAllNodes();
            }
        });
    }

    // 1. Left Tools Panel (Floating on left)
    m_leftToolsPanel = new UI::LeftToolsPanel(m_canvasWidget);
    connect(m_leftToolsPanel, &UI::LeftToolsPanel::toolChanged, this, [this](UI::CanvasTool tool) {
        if (m_canvasWidget->getActiveTool() != tool) {
            m_canvasWidget->setActiveTool(tool);
        }
        QString toolName = "Edit";
        if (tool == UI::CanvasTool::Cutter) toolName = "Cutter";
        else if (tool == UI::CanvasTool::Selection) toolName = "Selection";
        else if (tool == UI::CanvasTool::Reroute) toolName = "Reroute";
        m_statusLabel->setText(QString("Tool: %1").arg(toolName));
        updateStatusInfo();
    });

    connect(m_canvasWidget, &UI::CanvasWidget::toolChanged, this, [this](UI::CanvasTool tool) {
        if (m_leftToolsPanel->getActiveTool() != tool) {
            m_leftToolsPanel->setActiveTool(tool);
        }
        m_viewControlsBar->setDollyZoomActive(tool == UI::CanvasTool::DollyZoom);
        QString toolName = "Edit";
        if (tool == UI::CanvasTool::Cutter) toolName = "Cutter";
        else if (tool == UI::CanvasTool::Selection) toolName = "Selection";
        else if (tool == UI::CanvasTool::Reroute) toolName = "Reroute";
        else if (tool == UI::CanvasTool::DollyZoom) toolName = "Dolly Zoom";
        m_statusLabel->setText(QString("Tool: %1").arg(toolName));
        updateStatusInfo();
    });

    // 2. Bottom-Left View Controls Bar (Floating bottom-left)
    m_viewControlsBar = new UI::ViewControlsBar(m_canvasWidget);
    connect(m_viewControlsBar, &UI::ViewControlsBar::zoomInRequested, this, &MainWindow::onZoomIn);
    connect(m_viewControlsBar, &UI::ViewControlsBar::zoomOutRequested, this, &MainWindow::onZoomOut);
    connect(m_viewControlsBar, &UI::ViewControlsBar::resetZoomRequested, this, &MainWindow::onResetZoom);
    connect(m_viewControlsBar, &UI::ViewControlsBar::resetCameraRequested, this, &MainWindow::onResetZoom);
    connect(m_viewControlsBar, &UI::ViewControlsBar::dollyZoomToggled, this, [this](bool active) {
        m_canvasWidget->setActiveTool(active ? UI::CanvasTool::DollyZoom : UI::CanvasTool::Edit);
    });
    connect(m_viewControlsBar, &UI::ViewControlsBar::frameViewRequested, this, &MainWindow::onFrameAll);
    connect(m_viewControlsBar, &UI::ViewControlsBar::saveProjectRequested, this, &MainWindow::onSaveProject);
    connect(m_viewControlsBar, &UI::ViewControlsBar::loadProjectRequested, this, &MainWindow::onOpenProject);
    connect(m_viewControlsBar, &UI::ViewControlsBar::clearCanvasRequested, this, &MainWindow::onClearCanvas);
    connect(m_viewControlsBar, &UI::ViewControlsBar::controlsBarToggled, this, &MainWindow::repositionOverlayPanels);
    connect(m_viewControlsBar, &UI::ViewControlsBar::previewToggled, this, [this]() {
        if (m_bottomMediaDock) {
            bool isVis = m_bottomMediaDock->isVisible();
            m_bottomMediaDock->setVisible(!isVis);
            repositionOverlayPanels();
            m_appHeader->showToast(isVis ? "Media dock hidden" : "Media dock visible", "info");
        }
    });

    connect(m_viewControlsBar, &UI::ViewControlsBar::snapToGridToggled, m_canvasWidget, &UI::CanvasWidget::setSnapToGrid);
    connect(m_viewControlsBar, &UI::ViewControlsBar::smartGuidesToggled, m_canvasWidget, &UI::CanvasWidget::setSmartGuidesEnabled);
    connect(m_viewControlsBar, &UI::ViewControlsBar::wireStyleToggled, m_canvasWidget, &UI::CanvasWidget::setOrthogonalWires);

    connect(m_canvasWidget, &UI::CanvasWidget::snapToGridToggled, m_viewControlsBar, &UI::ViewControlsBar::setSnapToGrid);
    connect(m_canvasWidget, &UI::CanvasWidget::smartGuidesToggled, m_viewControlsBar, &UI::ViewControlsBar::setSmartGuides);
    connect(m_canvasWidget, &UI::CanvasWidget::wireStyleToggled, m_viewControlsBar, &UI::ViewControlsBar::setOrthogonalWire);
    connect(m_canvasWidget, &UI::CanvasWidget::zoomChanged, this, [this](float z) {
        m_viewControlsBar->updateZoom(z);
        m_zoomLabel->setText(QString("Zoom: %1%").arg(static_cast<int>(std::round(z * 100.0f))));
    });

    connect(m_viewControlsBar, &UI::ViewControlsBar::zoomSliderChanged, this, [this](float z) {
        m_canvasWidget->getCamera().setZoom(z);
        m_zoomLabel->setText(QString("Zoom: %1%").arg(static_cast<int>(std::round(z * 100.0f))));
    });

    // 3. Bottom Node Dock (Floating center bottom)
    m_bottomNodeDock = new UI::BottomNodeDock(m_canvasWidget);
    connect(m_bottomNodeDock, &UI::BottomNodeDock::dockToggled, this, &MainWindow::repositionOverlayPanels);
    connect(m_bottomNodeDock, &UI::BottomNodeDock::saveRequested, this, &MainWindow::onSaveProject);
    connect(m_bottomNodeDock, &UI::BottomNodeDock::loadRequested, this, &MainWindow::onOpenProject);
    connect(m_bottomNodeDock, &UI::BottomNodeDock::spawnNodeRequested, this, [this](Canvas::NodeKind kind) {
        float w = static_cast<float>(m_canvasWidget->width());
        float h = static_cast<float>(m_canvasWidget->height());
        Canvas::Point2D centerWorld = m_canvasWidget->getCamera().screenToWorld(w * 0.5f, h * 0.5f, w, h);
        m_canvasWidget->spawnNode(kind, centerWorld);
    });

    m_quickSearchOverlay = new UI::QuickSearchOverlay(this);
    connect(m_quickSearchOverlay, &UI::QuickSearchOverlay::nodeSelected, this, [this](Canvas::NodeKind kind, const Canvas::Point2D& worldPos) {
        m_canvasWidget->spawnNode(kind, worldPos);
        m_appHeader->showToast("Spawned node via Quick Search", "success");
    });

    connect(m_canvasWidget, &UI::CanvasWidget::quickSearchRequested, this, [this](const QPoint& screenPos, const Canvas::Point2D& worldPos) {
        m_quickSearchOverlay->showAt(screenPos, worldPos);
    });

    connect(m_bottomNodeDock, &UI::BottomNodeDock::openSearchRequested, this, [this]() {
        QPoint centerScreen = mapToGlobal(QPoint(width() / 2, height() / 2));
        float w = static_cast<float>(m_canvasWidget->width());
        float h = static_cast<float>(m_canvasWidget->height());
        Canvas::Point2D centerWorld = m_canvasWidget->getCamera().screenToWorld(w * 0.5f, h * 0.5f, w, h);
        m_quickSearchOverlay->showAt(centerScreen, centerWorld);
    });

    // 4. Bottom Media Dock (Floating bottom right - hidden by default)
    m_bottomMediaDock = new UI::BottomMediaDock(this);
    m_bottomMediaDock->hide();

    // 5. Debug Console Panel (Floating Debug Logs Overlay)
    m_debugConsolePanel = new UI::DebugConsolePanel(m_canvasWidget);
    m_debugConsolePanel->hide();
    connect(m_debugConsolePanel, &UI::DebugConsolePanel::expandedChanged, this, &MainWindow::repositionOverlayPanels);
    connect(m_debugConsolePanel, &UI::DebugConsolePanel::visibilityChanged, this, &MainWindow::repositionOverlayPanels);

    connect(m_bottomNodeDock, &UI::BottomNodeDock::openCatalogRequested, this, [this]() {
        auto* dlg = new UI::CatalogModal(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        connect(dlg, &UI::CatalogModal::spawnPresetRequested, this, [this](const UI::CatalogEntry& entry) {
            float w = static_cast<float>(m_canvasWidget->width());
            float h = static_cast<float>(m_canvasWidget->height());
            Canvas::Point2D centerWorld = m_canvasWidget->getCamera().screenToWorld(w * 0.5f, h * 0.5f, w, h);
            auto node = Canvas::NodeFactory::createNode(entry.defaultKind, m_canvasWidget->getScene().generateId(), centerWorld.x, centerWorld.y, entry.title.toStdString());
            if (node) {
                if (!entry.promptSnippet.isEmpty()) node->setContentText(entry.promptSnippet.toStdString());
                m_canvasWidget->getScene().clearSelection();
                node->setSelected(true);
                std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = { node };
                m_canvasWidget->getCommandHistory().executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_canvasWidget->getScene(), std::move(ents)));
                m_appHeader->showToast(QString("Spawned %1").arg(entry.title), "success");
            }
        });
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });

    connect(m_bottomNodeDock, &UI::BottomNodeDock::openHistoryRequested, this, [this]() {
        auto* dlg = new UI::HistoryModal(this);
        connect(dlg,&UI::HistoryModal::restoreToCanvasRequested,this,[this](const QString& path,const QString& prompt,const QJsonObject& recipe) {
            if(!QFile::exists(path)) {m_appHeader->showToast("History image file is missing","error");return;}
            const auto center=m_canvasWidget->getCamera().getPosition();
            auto node=Canvas::NodeFactory::createImageEditorNode(m_canvasWidget->getScene().generateId(),center.x,center.y);
            node->setImagePathA(path.toStdString());node->setEditorInputImages({path.toStdString()});node->setContentText(prompt.toStdString());
            Services::restoreImageRecipe(*node,recipe);
            m_canvasWidget->getCommandHistory().executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_canvasWidget->getScene(),std::vector<std::shared_ptr<Canvas::CanvasEntity>>{node}));m_canvasWidget->update();
        });
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });

    connect(m_bottomNodeDock, &UI::BottomNodeDock::openQueueRequested, this, [this]() {
        auto* dlg = new UI::TaskQueueModal(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });

    connect(m_bottomNodeDock, &UI::BottomNodeDock::runPipelineRequested, this, [this]() {
        m_canvasWidget->finishInNodeTextEdit();
        m_appHeader->startExecutionTimer();
        m_appHeader->setSystemStatus("Running Pipeline...", true);
        m_appHeader->showToast("Executing Canvas Graph Pipeline...", "info");

        Services::GraphExecutionEngine::instance().executeGraph(
            m_canvasWidget->getScene(),
            [this](bool success, const QString& msg) {
                m_appHeader->stopExecutionTimer();
                m_appHeader->setSystemStatus(success ? "Ready" : "Error", false);
                m_appHeader->showToast(msg, success ? "success" : "error");
                updateStatusInfo();
            }, m_activeTabId
        );
    });

    // Status bar setup (hidden for modern floating canvas HUD)
    QStatusBar* sbar = statusBar();
    sbar->hide();

    // 5. Canvas Status HUD (Floating bottom-right indicator)
    m_canvasStatusHud = new QWidget(m_canvasWidget);
    m_canvasStatusHud->setAttribute(Qt::WA_StyledBackground, true);
    m_canvasStatusHud->setStyleSheet(
        "QWidget {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #151e2d, stop:1 #0c121c);"
        "  border: 1px solid #263348;"
        "  border-radius: 8px;"
        "}"
        "QLabel {"
        "  color: #8395ad;"
        "  font-size: 11px;"
        "  font-weight: 500;"
        "  background: transparent;"
        "  border: none;"
        "}"
    );

    auto* hudShadow = new QGraphicsDropShadowEffect(m_canvasStatusHud);
    hudShadow->setBlurRadius(20);
    hudShadow->setColor(QColor(0, 0, 0, 160));
    hudShadow->setOffset(0, 4);
    m_canvasStatusHud->setGraphicsEffect(hudShadow);

    auto* hudLayout = new QHBoxLayout(m_canvasStatusHud);
    hudLayout->setContentsMargins(10, 4, 10, 4);
    hudLayout->setSpacing(8);

    m_statusLabel = new QLabel("Ready", m_canvasStatusHud);
    m_statusLabel->setStyleSheet("color: #38bdf8; font-weight: 600; background: transparent; border: none; font-size: 11px;");
    hudLayout->addWidget(m_statusLabel);

    auto* sep1 = new QLabel("•", m_canvasStatusHud);
    sep1->setStyleSheet("color: rgba(148, 163, 184, 0.35); background: transparent; border: none; font-size: 10px;");
    hudLayout->addWidget(sep1);

    m_entityCountLabel = new QLabel("Entities: 0", m_canvasStatusHud);
    hudLayout->addWidget(m_entityCountLabel);

    auto* sep2 = new QLabel("•", m_canvasStatusHud);
    sep2->setStyleSheet("color: rgba(148, 163, 184, 0.35); background: transparent; border: none; font-size: 10px;");
    hudLayout->addWidget(sep2);

    m_zoomLabel = new QLabel("Zoom: 100%", m_canvasStatusHud);
    hudLayout->addWidget(m_zoomLabel);

    m_canvasStatusHud->adjustSize();

    connect(m_canvasWidget, &UI::CanvasWidget::statusMessageChanged, this, [this](const QString& msg) {
        m_statusLabel->setText(msg);
        updateStatusInfo();
    });

    connect(m_canvasWidget, &UI::CanvasWidget::zoomChanged, this, [this](float zoom) {
        m_zoomLabel->setText(QString("Zoom: %1%").arg(static_cast<int>(zoom * 100.0f)));
        if (m_viewControlsBar) m_viewControlsBar->updateZoom(zoom);
        updateStatusInfo();
    });

    m_canvasWidget->getScene().setOnSceneChanged([this]() {
        updateStatusInfo();
    });
}

void MainWindow::createMenus() {
    QMenuBar* mb = m_customMenuBar ? m_customMenuBar : menuBar();

    // File Menu
    QMenu* fileMenu = mb->addMenu("&File");
    fileMenu->addAction("&Import Images...", this, &MainWindow::onImportImages, QKeySequence("Ctrl+I"));
    fileMenu->addAction("&Export Canvas Image...", this, &MainWindow::onExportCanvasImage, QKeySequence("Ctrl+E"));
    fileMenu->addSeparator();
    fileMenu->addAction("&Open Project...", this, &MainWindow::onOpenProject, QKeySequence::Open);
    fileMenu->addAction("&Save Project...", this, &MainWindow::onSaveProject, QKeySequence::Save);
    fileMenu->addSeparator();
    fileMenu->addAction("&Clear Canvas", this, &MainWindow::onClearCanvas);
    fileMenu->addSeparator();
    fileMenu->addAction("E&xit", this, &QWidget::close, QKeySequence::Quit);

    // Edit Menu
    QMenu* editMenu = mb->addMenu("&Edit");
    editMenu->addAction("&Undo", [this]() { m_canvasWidget->getCommandHistory().undo(); }, QKeySequence::Undo);
    editMenu->addAction("&Redo", [this]() { m_canvasWidget->getCommandHistory().redo(); }, QKeySequence::Redo);
    editMenu->addSeparator();
    editMenu->addAction("&Copy Selection", [this]() {
        if (m_canvasWidget->getTextController().isActive()) {
            m_canvasWidget->getTextController().copySelection();
        } else {
            m_canvasWidget->copySelectionToClipboard();
        }
    }, QKeySequence::Copy);
    editMenu->addAction("&Duplicate Selection", [this]() { m_canvasWidget->duplicateSelected(); }, QKeySequence("Ctrl+D"));
    editMenu->addAction("&Paste", [this]() {
        if (m_canvasWidget->getTextController().isActive()) {
            m_canvasWidget->getTextController().pasteFromClipboard(m_canvasWidget->getScene());
        } else {
            m_canvasWidget->pasteFromClipboard();
        }
    }, QKeySequence::Paste);
    editMenu->addAction("&Select All", [this]() {
        if (m_canvasWidget->getTextController().isActive()) {
            m_canvasWidget->getTextController().selectAll();
        } else {
            m_canvasWidget->getScene().selectAll();
        }
    }, QKeySequence::SelectAll);
    editMenu->addAction("&Delete Selected", [this]() { m_canvasWidget->deleteSelected(); }, QKeySequence::Delete);
    editMenu->addSeparator();

    // Align Nodes Submenu
    QMenu* alignMenu = editMenu->addMenu("📐 &Align Selected Nodes");
    alignMenu->setStyleSheet(mb->styleSheet());
    alignMenu->addAction("Align &Left", [this]() { m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::Left); });
    alignMenu->addAction("Align &Center Horizontal", [this]() { m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::CenterHorizontal); });
    alignMenu->addAction("Align &Right", [this]() { m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::Right); });
    alignMenu->addSeparator();
    alignMenu->addAction("Align &Top", [this]() { m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::Top); });
    alignMenu->addAction("Align &Center Vertical", [this]() { m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::CenterVertical); });
    alignMenu->addAction("Align &Bottom", [this]() { m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::Bottom); });
    alignMenu->addSeparator();
    alignMenu->addAction("Distribute &Horizontally", [this]() { m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::DistributeHorizontally); });
    alignMenu->addAction("Distribute &Vertically", [this]() { m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::DistributeVertically); });

    // Nodes Menu
    QMenu* nodesMenu = mb->addMenu("&Nodes");
    nodesMenu->addAction("⚡ &AI Image Editor", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::ImageEditor, Canvas::Point2D{0, 0}); });
    nodesMenu->addSeparator();
    nodesMenu->addAction("📝 &Text Input", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::TextInput, Canvas::Point2D{0, 0}); });
    nodesMenu->addAction("🖼️ &Image Viewer", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::ImageViewer, Canvas::Point2D{0, 0}); });
    nodesMenu->addAction("📥 Image &Input", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::ImageInput, Canvas::Point2D{0, 0}); });
    nodesMenu->addAction("⚙️ &Prompt Processor", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::PromptProcessor, Canvas::Point2D{0, 0}); });
    nodesMenu->addAction("🎨 Image &Output", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::ImageOutput, Canvas::Point2D{0, 0}); });
    nodesMenu->addSeparator();
    nodesMenu->addAction("👤 &Character Card", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::CharacterCard, Canvas::Point2D{0, 0}); });
    nodesMenu->addAction("🔍 Image &Analyzer", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::ImageAnalyzer, Canvas::Point2D{0, 0}); });
    nodesMenu->addAction("🌐 &Translator", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::Translator, Canvas::Point2D{0, 0}); });
    nodesMenu->addAction("💬 &Gemini Chat", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::GeminiChat, Canvas::Point2D{0, 0}); });
    nodesMenu->addSeparator();
    nodesMenu->addAction("📌 &Note", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::Note, Canvas::Point2D{0, 0}); });
    nodesMenu->addAction("• &Reroute Dot", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::RerouteDot, Canvas::Point2D{0, 0}); });

    // View Menu
    QMenu* viewMenu = mb->addMenu("&View");
    viewMenu->addAction("⛶ Toggle &Full Screen", this, &MainWindow::toggleFullScreenMode, QKeySequence("Ctrl+F"));
    viewMenu->addAction("&Frame Selection / All", this, &MainWindow::onFrameAll, QKeySequence(Qt::Key_F));
    viewMenu->addAction("&Reset Zoom (100%)", this, &MainWindow::onResetZoom, QKeySequence("Ctrl+0"));
    viewMenu->addAction("Zoom &In", this, &MainWindow::onZoomIn, QKeySequence::ZoomIn);
    viewMenu->addAction("Zoom &Out", this, &MainWindow::onZoomOut, QKeySequence::ZoomOut);
    viewMenu->addSeparator();
    viewMenu->addAction("📊 &Graph Statistics & Telemetry...", [this]() {
        auto* dlg = new UI::StatisticsModal(m_canvasWidget->getScene(), m_canvasWidget->getCamera(), m_canvasWidget->getCurrentFps(), m_canvasWidget->getCurrentFrameTimeMs(), this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    }, QKeySequence(Qt::Key_F2));
    viewMenu->addAction("⏳ &Task Queue...", [this]() {
        auto* dlg = new UI::TaskQueueModal(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    }, QKeySequence("Ctrl+T"));
    viewMenu->addAction("🕒 &Generation History...", [this]() {
        auto* dlg = new UI::HistoryModal(this);
        connect(dlg,&UI::HistoryModal::restoreToCanvasRequested,this,[this](const QString& path,const QString& prompt,const QJsonObject& recipe) {
            if(!QFile::exists(path)) {m_appHeader->showToast("History image file is missing","error");return;}
            const auto center=m_canvasWidget->getCamera().getPosition();
            auto node=Canvas::NodeFactory::createImageEditorNode(m_canvasWidget->getScene().generateId(),center.x,center.y);
            node->setImagePathA(path.toStdString());node->setEditorInputImages({path.toStdString()});node->setContentText(prompt.toStdString());
            Services::restoreImageRecipe(*node,recipe);
            m_canvasWidget->getCommandHistory().executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_canvasWidget->getScene(),std::vector<std::shared_ptr<Canvas::CanvasEntity>>{node}));m_canvasWidget->update();
        });
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    }, QKeySequence("Ctrl+H"));
    viewMenu->addAction("💡 &Preset & Prompt Catalog...", [this]() {
        auto* dlg = new UI::CatalogModal(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setModal(false);
        connect(dlg, &UI::CatalogModal::spawnPresetRequested, this, [this](const UI::CatalogEntry& entry) {
            float w = static_cast<float>(m_canvasWidget->width());
            float h = static_cast<float>(m_canvasWidget->height());
            Canvas::Point2D centerWorld = m_canvasWidget->getCamera().screenToWorld(w * 0.5f, h * 0.5f, w, h);
            auto node = Canvas::NodeFactory::createNode(entry.defaultKind, m_canvasWidget->getScene().generateId(), centerWorld.x, centerWorld.y, entry.title.toStdString());
            if (node) {
                if (!entry.promptSnippet.isEmpty()) node->setContentText(entry.promptSnippet.toStdString());
                m_canvasWidget->getScene().clearSelection();
                node->setSelected(true);
                std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = { node };
                m_canvasWidget->getCommandHistory().executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_canvasWidget->getScene(), std::move(ents)));
                m_appHeader->showToast(QString("Spawned %1").arg(entry.title), "success");
            }
        });
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    }, QKeySequence("Ctrl+K"));
    viewMenu->addSeparator();
    viewMenu->addAction("🖥️ &Debug Console Log...", [this]() {
        if (m_debugConsolePanel) {
            m_debugConsolePanel->toggleVisible();
            repositionOverlayPanels();
        }
    }, QKeySequence(Qt::Key_F12));
    viewMenu->addAction("Toggle &Performance HUD (F3)", [this]() { m_canvasWidget->toggleDebugOverlay(); }, QKeySequence(Qt::Key_F3));

    // Benchmark Menu
    QMenu* benchmarkMenu = mb->addMenu("&Benchmark");
    benchmarkMenu->addAction("Spawn &100 Entities", [this]() { onSpawnBenchmark(100); });
    benchmarkMenu->addAction("Spawn &500 Entities", [this]() { onSpawnBenchmark(500); });
    benchmarkMenu->addAction("Spawn &1,000 Entities", [this]() { onSpawnBenchmark(1000); });
    benchmarkMenu->addAction("Spawn &5,000 Entities", [this]() { onSpawnBenchmark(5000); });

    // Settings Menu
    QMenu* settingsMenu = mb->addMenu("&Settings");
    settingsMenu->addAction("🔑 &API Keys & AI Config...", this, &MainWindow::onOpenApiKeySettings);

    // Help Menu
    QMenu* helpMenu = mb->addMenu("&Help");
    helpMenu->addAction("&Controls & Shortcuts...", this, &MainWindow::onShowHelp, QKeySequence::HelpContents);
    helpMenu->addAction("&About PromptModifier2", [this]() {
        QMessageBox::about(this, "About PromptModifier2 Canvas",
            "<h3>PromptModifier2 - GPU Infinite Canvas (v0.1.0)</h3>"
            "<p>Milestone 1 Architecture Prototype</p>"
            "<p>Native C++20 + Qt 6 + Direct3D 11 GPU-accelerated infinite reference canvas with Google Gemini & Imagen 3 AI integration.</p>");
    });
}

void MainWindow::applyDarkTheme() {
    QPalette darkPalette;
    darkPalette.setColor(QPalette::Window, QColor(24, 26, 30));
    darkPalette.setColor(QPalette::WindowText, QColor(220, 225, 235));
    darkPalette.setColor(QPalette::Base, QColor(18, 20, 24));
    darkPalette.setColor(QPalette::AlternateBase, QColor(28, 31, 36));
    darkPalette.setColor(QPalette::ToolTipBase, QColor(23, 31, 44));
    darkPalette.setColor(QPalette::ToolTipText, QColor(241, 245, 249));
    darkPalette.setColor(QPalette::Text, QColor(220, 225, 235));
    darkPalette.setColor(QPalette::Button, QColor(32, 35, 42));
    darkPalette.setColor(QPalette::ButtonText, QColor(220, 225, 235));
    darkPalette.setColor(QPalette::BrightText, Qt::red);
    darkPalette.setColor(QPalette::Highlight, QColor(0, 120, 212));
    darkPalette.setColor(QPalette::HighlightedText, Qt::white);
    qApp->setPalette(darkPalette);

    qApp->setStyleSheet(
        "QToolTip {"
        "  background-color: #171f2c;"
        "  color: #f1f5f9;"
        "  border: 1px solid #334155;"
        "  border-radius: 7px;"
        "  padding: 6px 10px;"
        "  font-size: 11px;"
        "  font-weight: 500;"
        "}"
    );
}

void MainWindow::updateStatusInfo() {
    if (!m_canvasWidget) return;
    size_t total = m_canvasWidget->getScene().getTotalEntityCount();
    size_t selected = m_canvasWidget->getScene().getSelectedCount();

    if (m_entityCountLabel) {
        if (selected > 0) {
            m_entityCountLabel->setText(QString("Entities: %1 (%2 selected)").arg(total).arg(selected));
        } else {
            m_entityCountLabel->setText(QString("Entities: %1").arg(total));
        }
    }

    float zoom = m_canvasWidget->getCamera().getZoom();
    if (m_zoomLabel) {
        m_zoomLabel->setText(QString("Zoom: %1%").arg(static_cast<int>(zoom * 100.0f)));
    }

    if (m_canvasStatusHud) {
        m_canvasStatusHud->adjustSize();
        int canW = m_canvasWidget->width();
        int canH = m_canvasWidget->height();
        int hudW = m_canvasStatusHud->width();
        int hudH = m_canvasStatusHud->height();
        m_canvasStatusHud->move(canW - hudW - 16, canH - hudH - 16);
        m_canvasStatusHud->raise();
    }
}

void MainWindow::applyImageResult(const QString& document,quint64 id,int frame,const QString& path,const QString& token) {
    if(frame<0 || frame>1024 || path.isEmpty()) return;
            if(!m_tabStates.contains(document)) return;
            if(document==m_activeTabId) {
                auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_canvasWidget->getScene().getEntity(id));
                if(!node || node->getProperty("generation_token","")!=token.toStdString()) return;
                auto outputs=node->getEditorOutputImages();if(frame>=int(outputs.size())) outputs.resize(frame+1);
                outputs[frame]=path.toStdString();node->setEditorOutputImages(outputs);node->setOutputImagePath(path.toStdString());
                if(node->getKind()==Canvas::NodeKind::ImageOutput) node->setImagePathA(path.toStdString());
                node->markDirty();m_canvasWidget->update();return;
            }
            auto& state=m_tabStates[document];
            auto root=QJsonDocument::fromJson(state.data).object();auto entities=root["entities"].toArray();
            for(int i=0;i<entities.size();++i) {
                auto entity=entities[i].toObject();if(quint64(entity["id"].toInteger())!=id) continue;
                auto props=entity["properties"].toObject();if(props["generation_token"].toString()!=token) return;
                auto outputs=entity["editorOutputImages"].toArray();while(outputs.size()<=frame) outputs.append("");outputs[frame]=path;
                entity["editorOutputImages"]=outputs;entity["outputImagePath"]=path;
                if(entity["kind"].toInt()==int(Canvas::NodeKind::ImageOutput)) entity["imagePathA"]=path;
                entities[i]=entity;root["entities"]=entities;
                state.data=QJsonDocument(root).toJson(QJsonDocument::Compact);state.isModified=true;return;
            }

}

QByteArray MainWindow::serializeWorkspace() const {
    QJsonArray tabs;
    for(const auto& tab:m_appHeader->getTabsBar()->tabs()) {
        auto it=m_tabStates.find(tab.id);if(it==m_tabStates.end()) continue;
        QByteArray data=tab.id==m_activeTabId?Serialization::SceneSerializer::serializeToByteArray(m_canvasWidget->getScene(),m_canvasWidget->getCamera()):it->second.data;
        if(data.isEmpty()) { Canvas::CanvasScene empty;Canvas::CanvasCamera camera;data=Serialization::SceneSerializer::serializeToByteArray(empty,camera); }
        tabs.append(QJsonObject{{"id",tab.id},{"name",it->second.name},{"canvas",QJsonDocument::fromJson(data).object()}});
    }
    return QJsonDocument(QJsonObject{{"format","PromptModifier2.Project"},{"version",1},{"activeTabId",m_activeTabId},{"tabs",tabs}}).toJson(QJsonDocument::Indented);
}

void MainWindow::restoreBatchResults() {
    for(const auto& job:Services::BatchImageService::instance().jobs())
        for(const auto& item:job.items) if(!item.output.isEmpty())
            applyImageResult(job.document,job.nodeId,item.frame,item.output,job.originToken);
}

void MainWindow::restoreActiveGenerationState() {
    for(const auto& [id,entity]:m_canvasWidget->getScene().getAllEntities()) {
        auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);if(!node) continue;
        const auto owner=m_activeTabId+":"+QString::number(id);QStringList tasks;
        for(const auto& task:Services::GenerationQueue::instance().tasks()) if(task.owner==owner) {
            if(!Services::GenerationQueue::terminal(task.state)) tasks<<task.id;
            if(node->getKind()==Canvas::NodeKind::ImageEditor && task.generationToken==QString::fromStdString(node->getProperty("generation_token","")) && task.frame>=0 && task.frame<64) {
                const auto state=task.state==Services::TaskState::Completed ? QString("done") : Services::GenerationQueue::stateName(task.state).toLower();
                node->setProperty("frame_status_"+std::to_string(task.frame),state.toStdString());
                node->setProperty("frame_error_"+std::to_string(task.frame),task.error.toStdString());
            }
        }
        QString batch;
        for(const auto& job:Services::BatchImageService::instance().jobs()) if(job.document==m_activeTabId && job.nodeId==id) {
            if(!Services::BatchImageService::terminal(job.state)) batch=job.id;
            if(job.originToken==QString::fromStdString(node->getProperty("generation_token",""))) for(const auto& item:job.items) {
                const bool terminal=Services::BatchImageService::terminal(job.state);
                const std::string state=!item.output.isEmpty()?"done":(!terminal?"queued":(job.state.contains("CANCEL")?"cancelled":"failed"));
                node->setProperty("frame_status_"+std::to_string(item.frame),state);
                node->setProperty("frame_error_"+std::to_string(item.frame),item.error.toStdString());
            }
        }
        node->setProperty("active_task_ids",tasks.join(';').toStdString());node->setProperty("active_batch_id",batch.toStdString());node->setGenerating(!tasks.isEmpty() || !batch.isEmpty());
    }
}

bool MainWindow::verifyNativeWorkspace(QString* error) {
    auto fail=[error](const QString& message){if(error)*error=message;return false;};
    if(!m_canvasWidget->rendererReady()) return fail("Direct3D 11 initialization failed.");
    const QString original=m_activeTabId;
    auto node=Canvas::NodeFactory::createImageEditorNode(m_canvasWidget->getScene().generateId(),20,30);
    node->setEditorOutputImages({"fixture-frame.png"});
    m_canvasWidget->getScene().addEntity(node);
    onTabAdded();onTabAdded();
    const auto bytes=serializeWorkspace();
    if(QJsonDocument::fromJson(bytes).object()["tabs"].toArray().size()!=3) return fail("Workspace dropped tabs.");
    if(!loadWorkspace(bytes) || m_tabStates.size()!=3) return fail("Workspace reload failed.");
    onTabSwitched(original);
    auto restored=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_canvasWidget->getScene().getEntity(node->getId()));
    if(!restored || restored->getEditorOutputImages().size()!=1) return fail("Editor frame lost in project reload.");
    const auto before=serializeWorkspace();
    if(loadWorkspace("{\"format\":\"PromptModifier2.Project\",\"version\":1,\"tabs\":[{}]}")) return fail("Invalid project accepted.");
    if(before!=serializeWorkspace()) return fail("Invalid project modified live workspace.");
    UI::TaskQueueModal queue(this);queue.refreshTasks();UI::HistoryModal history(this);
    UI::ImageEditorSettingsDialog editorSettings(restored,this);
    const auto previewRoot=QCoreApplication::applicationDirPath();
    QImage fixture(128,96,QImage::Format_RGB32);fixture.fill(QColor(28,120,160));
    const auto fixturePath=previewRoot+"/editor-preview-fixture.png";if(!fixture.save(fixturePath))return fail("Preview fixture write failed.");
    restored->setEditorInputImages(std::vector<std::string>(25,fixturePath.toStdString()));restored->setEditorInputImagesB({fixturePath.toStdString()});
    restored->setSequenceMode(true);restored->setSequenceFrameCount(64);restored->setEditorRangeEnd(64);restored->setEditorOutputImages(std::vector<std::string>(64,fixturePath.toStdString()));
    Canvas::EditorCanvasPaging::turn(*restored,false,1);Canvas::EditorCanvasPaging::turn(*restored,true,1);
    Rendering::NodeUiRenderer preview;
    if(!preview.renderNodeImage(*restored).save(previewRoot+"/editor-canvas-page2.png"))return fail("Editor canvas rendering failed.");
    restored->setProperty("editor_source_bank","B");
    if(!preview.renderNodeImage(*restored).save(previewRoot+"/editor-canvas-source-b.png"))return fail("Editor B rendering failed.");
    if (!m_trayManager) return fail("TrayManager not initialized.");
    QIcon iconCheck(":/icons/icon.png");
    if (iconCheck.isNull()) return fail("Application icon resource :/icons/icon.png missing.");
    QIcon trayCheck(":/icons/tray-icon.png");
    if (trayCheck.isNull()) return fail("Tray icon resource :/icons/tray-icon.png missing.");
    return true;
}

bool MainWindow::loadWorkspace(const QByteArray& data) {
    const auto root=QJsonDocument::fromJson(data).object();
    if(root["format"].toString()!="PromptModifier2.Project" || root["version"].toInt()!=1 || !root["tabs"].isArray()) return false;
    const auto tabs=root["tabs"].toArray();if(tabs.isEmpty() || tabs.size()>500) return false;
    std::unordered_map<QString,TabState> states;std::vector<UI::ProjectTab> ui;
    for(const auto& value:tabs) {
        const auto tab=value.toObject();const auto id=tab["id"].toString();const auto name=tab["name"].toString();
        if(id.isEmpty() || states.contains(id) || !tab["canvas"].isObject()) return false;
        const auto bytes=QJsonDocument(tab["canvas"].toObject()).toJson(QJsonDocument::Compact);
        Canvas::CanvasScene validation;Canvas::CanvasCamera camera;
        if(!Serialization::SceneSerializer::deserializeFromByteArray(bytes,validation,camera)) return false;
        states[id]=TabState{id,name,{},bytes,false};ui.push_back({id,name,false});
    }
    QString active=root["activeTabId"].toString();if(!states.contains(active)) active=ui.front().id;
    Services::GraphExecutionEngine::instance().cancelExecution();
    m_tabStates=std::move(states);m_activeTabId=active;m_canvasWidget->setDocumentId(active);
    m_appHeader->getTabsBar()->setTabs(ui,active);
    Serialization::SceneSerializer::deserializeFromByteArray(m_tabStates[active].data,m_canvasWidget->getScene(),m_canvasWidget->getCamera());
    m_canvasWidget->getCommandHistory().clear();restoreBatchResults();restoreActiveGenerationState();m_canvasWidget->update();updateStatusInfo();return true;
}

bool MainWindow::loadReactProject(const QByteArray& data) {
    const auto root = QJsonDocument::fromJson(data).object();
    if (!root.contains("tabs") || !root["tabs"].isArray()) return false;
    const auto tabs = root["tabs"].toArray();
    if (tabs.isEmpty() || tabs.size() > 500) return false;

    std::unordered_map<QString, TabState> states;
    std::vector<UI::ProjectTab> ui;
    for (const auto& value : tabs) {
        const auto tab = value.toObject();
        const auto id = tab["id"].toString();
        const auto name = tab["name"].toString();
        if (id.isEmpty() || states.contains(id)) return false;

        QJsonObject stateObj = tab["state"].toObject();
        Canvas::CanvasScene tabScene;
        Canvas::CanvasCamera tabCamera;
        if (!Serialization::SceneSerializer::importReactCanvas(stateObj, tabScene, tabCamera, m_canvasWidget->size())) return false;

        const auto bytes = Serialization::SceneSerializer::serializeToByteArray(tabScene, tabCamera);
        states[id] = TabState{id, name, {}, bytes, false};
        ui.push_back({id, name, false});
    }

    QString active = root["activeTabId"].toString();
    if (!states.contains(active)) active = ui.front().id;

    Services::GraphExecutionEngine::instance().cancelExecution();
    m_tabStates = std::move(states);
    m_activeTabId = active;
    m_canvasWidget->setDocumentId(active);
    m_appHeader->getTabsBar()->setTabs(ui, active);
    Serialization::SceneSerializer::deserializeFromByteArray(m_tabStates[active].data, m_canvasWidget->getScene(), m_canvasWidget->getCamera());
    m_canvasWidget->getCommandHistory().clear();
    restoreBatchResults();
    restoreActiveGenerationState();
    m_canvasWidget->update();
    updateStatusInfo();
    return true;
}

void MainWindow::onOpenProject() {
    const auto path=QFileDialog::getOpenFileName(this,"Open Project / Canvas",{},"Supported files (*.pmpx *.pmcx *.pmp *.pmc *.pmproj *.json);;Native project (*.pmpx);;Native canvas (*.pmcx);;React project (*.pmp);;React canvas (*.pmc);;All files (*.*)");
    if(path.isEmpty()) return;
    QFile file(path);if(!file.open(QIODevice::ReadOnly)) {QMessageBox::warning(this,"Open failed",file.errorString());return;}
    const auto data=file.readAll();const auto root=QJsonDocument::fromJson(data).object();bool ok=false;
    if(root["format"].toString()=="PromptModifier2.Project") {ok=loadWorkspace(data);if(ok)m_projectPath=path;}
    else if(root["type"].toString()=="prompt-modifier-project" || (root.contains("tabs") && root["tabs"].isArray() && !root.contains("format"))) {
        ok=loadReactProject(data);if(ok)m_projectPath=path;
    }
    else {
        const bool reactCanvas=root["type"].toString()=="prompt-modifier-canvas" || (!root.contains("format") && root["nodes"].isArray());
        ok=reactCanvas?Serialization::SceneSerializer::importReactCanvas(root,m_canvasWidget->getScene(),m_canvasWidget->getCamera(),m_canvasWidget->size()):Serialization::SceneSerializer::deserializeFromByteArray(data,m_canvasWidget->getScene(),m_canvasWidget->getCamera());
        if(ok) {
            Services::GraphExecutionEngine::instance().cancelExecution();m_canvasWidget->getCommandHistory().clear();
            auto& state=m_tabStates[m_activeTabId];state.filePath=path;state.name=QFileInfo(path).completeBaseName();
            m_appHeader->getTabsBar()->renameTab(m_activeTabId,state.name);m_canvasWidget->update();updateStatusInfo();
        }
    }
    if(!ok) QMessageBox::warning(this,"Open failed","Unsupported or damaged document.");
    else m_appHeader->showToast("Document loaded","success");
}

void MainWindow::onSaveProject() {
    if (m_canvasWidget) m_canvasWidget->finishInNodeTextEdit();
    QString selected;
    auto path=QFileDialog::getSaveFileName(this,"Save Project / Canvas",m_projectPath.isEmpty()?"project.pmpx":m_projectPath,"Native project (*.pmpx);;Native canvas (*.pmcx)",&selected);
    if(path.isEmpty()) return;
    const bool canvas=selected.contains("pmcx") || QFileInfo(path).suffix().compare("pmcx",Qt::CaseInsensitive)==0;
    if(QFileInfo(path).suffix().isEmpty()) path+=canvas?".pmcx":".pmpx";
    const auto bytes=canvas?Serialization::SceneSerializer::serializeToByteArray(m_canvasWidget->getScene(),m_canvasWidget->getCamera()):serializeWorkspace();
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {QMessageBox::warning(this,"Save failed",file.errorString());return;}
    if(canvas) m_tabStates[m_activeTabId].filePath=path;else m_projectPath=path;
    m_appHeader->showToast(canvas?"Canvas saved (.pmcx)":"All tabs saved (.pmpx)","success");
}
void MainWindow::onImportImages() {
    QStringList files = QFileDialog::getOpenFileNames(
        this,
        "Import Images",
        "",
        "Image Files (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tiff);;All Files (*.*)"
    );

    if (!files.isEmpty()) {
        Canvas::Point2D center = m_canvasWidget->getCamera().getPosition();
        m_canvasWidget->importImageFiles(files, center);
    }
}

void MainWindow::onClearCanvas() {
    if (QMessageBox::question(this, "Clear Canvas", "Are you sure you want to clear all entities from the canvas?", QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
        m_canvasWidget->getScene().clear();
        m_canvasWidget->getCommandHistory().clear();
        m_statusLabel->setText("Canvas cleared.");
        updateStatusInfo();
    }
}

void MainWindow::toggleFullScreenMode() {
    if (isFullScreen()) {
        if (m_wasMaximizedBeforeFullScreen) {
            showMaximized();
        } else {
            showNormal();
        }
    } else {
        m_wasMaximizedBeforeFullScreen = isMaximized();
        showFullScreen();
    }
}

void MainWindow::onFrameAll() {
    m_canvasWidget->frameSelectionOrAll();
    updateStatusInfo();
}

void MainWindow::onResetZoom() {
    m_canvasWidget->getCamera().setPosition(0.0f, 0.0f);
    m_canvasWidget->getCamera().setZoom(1.0f);
    emit m_canvasWidget->zoomChanged(1.0f);
    updateStatusInfo();
}

void MainWindow::onZoomIn() {
    float cur = m_canvasWidget->getCamera().getZoom();
    float nextZoom = std::clamp(cur * 1.15f, 0.10f, 3.00f);
    m_canvasWidget->getCamera().setZoom(nextZoom);
    emit m_canvasWidget->zoomChanged(nextZoom);
    updateStatusInfo();
}

void MainWindow::onZoomOut() {
    float cur = m_canvasWidget->getCamera().getZoom();
    float nextZoom = std::clamp(cur / 1.15f, 0.10f, 3.00f);
    m_canvasWidget->getCamera().setZoom(nextZoom);
    emit m_canvasWidget->zoomChanged(nextZoom);
    updateStatusInfo();
}

void MainWindow::onSpawnBenchmark(int count) {
    m_canvasWidget->spawnBenchmarkGrid(count);
    updateStatusInfo();
}

void MainWindow::onOpenApiKeySettings() {
    auto* dlg = new UI::ApiKeyDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(false);
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void MainWindow::onShowHelp() {
    auto* dlg = new UI::HelpModal(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(false);
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void MainWindow::repositionOverlayPanels() {
    if (!m_centralContainer || !m_canvasWidget) return;
    int winW = m_centralContainer->width();
    int winH = m_centralContainer->height();
    if (winW <= 0 || winH <= 0) {
        winW = width();
        winH = height();
    }

    bool isMax = isMaximized() || isFullScreen();
    int margin = isMax ? 0 : 3;

    // 1. App Header across the top
    int topOffset = margin;
    if (m_appHeader) {
        int hdrH = m_appHeader->sizeHint().height();
        m_appHeader->setGeometry(margin, margin, winW - (margin * 2), hdrH);
        m_appHeader->show();
        m_appHeader->raise();
        topOffset = margin + hdrH;
    }

    // 2. Custom Collapsible Menu Bar (if revealed via Alt key)
    if (m_customMenuBar && m_customMenuBar->isVisible()) {
        m_customMenuBar->setGeometry(margin, topOffset, winW - (margin * 2), 28);
        m_customMenuBar->show();
        m_customMenuBar->raise();
        topOffset += 28;
    }

    // 3. Direct3D 11 Canvas occupies the area below header
    int canvasH = qMax(100, winH - topOffset - margin);
    m_canvasWidget->setGeometry(margin, topOffset, winW - (margin * 2), canvasH);
    m_canvasWidget->lower();

    int bottomMargin = 16;

    // 5. View Controls Bar: Vertical on left by default; Horizontal if window width >= 1920px
    int vcY = canvasH - 50;
    if (m_viewControlsBar) {
        Qt::Orientation desiredOrientation = (winW >= 1920) ? Qt::Horizontal : Qt::Vertical;
        if (m_viewControlsBar->orientation() != desiredOrientation) {
            m_viewControlsBar->setOrientation(desiredOrientation);
        }
        m_viewControlsBar->adjustSize();
        vcY = qMax(16, canvasH - m_viewControlsBar->height() - bottomMargin);
        m_viewControlsBar->move(16, vcY);
        m_viewControlsBar->show();
        m_viewControlsBar->raise();
    }

    // 4. Left Tools Panel (Floating Pill inside Canvas with vertical rail dragging)
    if (m_leftToolsPanel) {
        m_leftToolsPanel->clampPosition(canvasH, vcY);
        m_leftToolsPanel->show();
        m_leftToolsPanel->raise();
    }

    // 6. Bottom Node Dock (Centered Bottom Dock inside Canvas)
    if (m_bottomNodeDock) {
        m_bottomNodeDock->reposition(winW - (margin * 2), canvasH, bottomMargin);
    }

    // 7. Bottom Media Dock (Bottom Right inside Canvas - only if visible)
    if (m_bottomMediaDock && m_bottomMediaDock->isVisible()) {
        int mediaW = 460;
        int mediaX = (winW - (margin * 2)) - mediaW - 16;
        int mediaY = canvasH - m_bottomMediaDock->height() - bottomMargin;
        m_bottomMediaDock->resize(mediaW, m_bottomMediaDock->height());
        m_bottomMediaDock->move(mediaX, qMax(16, mediaY));
        m_bottomMediaDock->show();
        m_bottomMediaDock->raise();
    }

    // 8. Canvas Status HUD (Floating Bottom Right Badge inside Canvas)
    if (m_canvasStatusHud) {
        m_canvasStatusHud->adjustSize();
        int hudW = m_canvasStatusHud->width();
        int hudH = m_canvasStatusHud->height();
        int hudX = (winW - (margin * 2)) - hudW - 16;
        int hudY = canvasH - hudH - bottomMargin;
        m_canvasStatusHud->move(hudX, qMax(16, hudY));
        m_canvasStatusHud->show();
        m_canvasStatusHud->raise();
    }

    // 9. Debug Console Panel (Floating above bottom dock inside Canvas)
    if (m_debugConsolePanel && m_debugConsolePanel->isVisible()) {
        int consoleW = qMin(760, winW - 48);
        int consoleH = m_debugConsolePanel->isExpanded() ? qMin(520, canvasH - 60) : 260;
        int consoleX = (winW - (margin * 2) - consoleW) / 2;
        int dockH = 0;
        if (m_bottomNodeDock && m_bottomNodeDock->getMainDockWidget() && m_bottomNodeDock->getMainDockWidget()->isVisible()) {
            dockH += m_bottomNodeDock->getMainDockWidget()->height();
        }
        if (m_bottomNodeDock && m_bottomNodeDock->getTopPillWidget() && m_bottomNodeDock->getTopPillWidget()->isVisible()) {
            dockH += m_bottomNodeDock->getTopPillWidget()->height();
        }
        int consoleY = qMax(16, canvasH - consoleH - dockH - bottomMargin - 8);
        m_debugConsolePanel->setGeometry(consoleX, consoleY, consoleW, consoleH);
        m_debugConsolePanel->raise();
    }
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    repositionOverlayPanels();
}

void MainWindow::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);
    repositionOverlayPanels();
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(winId());
    int cornerPreference = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &cornerPreference, sizeof(cornerPreference));
    COLORREF darkBorder = RGB(0x28, 0x37, 0x4d);
    DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &darkBorder, sizeof(darkBorder));
#endif
}

void MainWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::WindowStateChange) {
        if (isMinimized()) {
            if (m_trayManager) {
                m_trayManager->handleMinimizeEvent();
            }
        }
        if (m_centralContainer) {
            if (isMaximized() || isFullScreen()) {
                m_centralContainer->setStyleSheet("#centralContainer { background-color: #0b0f17; border: none; border-radius: 0px; }");
            } else {
                m_centralContainer->setStyleSheet("#centralContainer { background-color: #0b0f17; border: 1px solid #28374d; border-radius: 10px; }");
            }
        }
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (m_trayManager && m_trayManager->handleCloseEvent()) {
        event->ignore();
        return;
    }
    onAutosaveTick();
    event->accept();
}

void MainWindow::onExportCanvasImage() {
    QString path = QFileDialog::getSaveFileName(this, "Export Canvas to High-Res Image", "canvas_export.png", "PNG Image (*.png);;JPEG Image (*.jpg *.jpeg)");
    if (!path.isEmpty()) {
        m_canvasWidget->exportCanvasToImage(path);
        m_appHeader->showToast("Exported canvas image!", "success");
    }
}

void MainWindow::onAutosaveTick() {
    if (!m_canvasWidget) return;
    m_canvasWidget->getTextController().flushToNode(m_canvasWidget->getScene());
    QString autoDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/PromptModifier2/Autosave";
    QDir().mkpath(autoDir);
    QString autoPath = autoDir + "/session_autosave.pmpx";
    QSaveFile file(autoPath); const auto bytes=serializeWorkspace();
    if(file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size()) file.commit();
}

void MainWindow::onTabSwitched(const QString& tid) {
    if (tid == m_activeTabId) return;
    if (m_canvasWidget) m_canvasWidget->finishInNodeTextEdit();
    Services::GraphExecutionEngine::instance().cancelExecution();

    // 1. Save current active tab state
    if (m_tabStates.find(m_activeTabId) != m_tabStates.end()) {
        m_tabStates[m_activeTabId].data = Serialization::SceneSerializer::serializeToByteArray(
            m_canvasWidget->getScene(), m_canvasWidget->getCamera()
        );
    }

    // 2. Switch to target tab
    m_activeTabId = tid;
    m_canvasWidget->setDocumentId(tid);
    if (m_appHeader && m_appHeader->getTabsBar()) {
        m_appHeader->getTabsBar()->setActiveTab(tid);
    }

    auto it = m_tabStates.find(tid);
    if (it != m_tabStates.end()) {
        if (!it->second.data.isEmpty()) {
            Serialization::SceneSerializer::deserializeFromByteArray(
                it->second.data, m_canvasWidget->getScene(), m_canvasWidget->getCamera()
            );
        } else {
            m_canvasWidget->getScene().clear();
        }
        m_canvasWidget->getCommandHistory().clear();
        restoreActiveGenerationState();
        updateStatusInfo();
        m_appHeader->showToast(QString("Switched to %1").arg(it->second.name), "info");
    }
}

void MainWindow::onTabAdded() {
    if (m_canvasWidget) m_canvasWidget->finishInNodeTextEdit();
    QString tid = "tab_"+QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString tname = QString("Canvas %1").arg(m_tabCounter++);

    // 1. Save current active tab state first
    if (m_tabStates.find(m_activeTabId) != m_tabStates.end()) {
        m_tabStates[m_activeTabId].data = Serialization::SceneSerializer::serializeToByteArray(
            m_canvasWidget->getScene(), m_canvasWidget->getCamera()
        );
    }

    // 2. Create empty state
    m_tabStates[tid] = TabState{
        tid,
        tname,
        "",
        QByteArray(),
        false
    };

    if (m_appHeader->getTabsBar()) {
        m_appHeader->getTabsBar()->addTab(tid, tname);
    }

    m_activeTabId = tid;
    m_canvasWidget->setDocumentId(tid);
    m_canvasWidget->getScene().clear();
    m_canvasWidget->getCommandHistory().clear();
    updateStatusInfo();
    m_appHeader->showToast(QString("Created %1").arg(tname), "success");
}

void MainWindow::onTabClosed(const QString& tid) {
    if (m_tabStates.size() <= 1) {
        m_appHeader->showToast("Cannot close the only canvas tab", "warning");
        return;
    }

    m_tabStates.erase(tid);
    if (m_appHeader->getTabsBar()) {
        m_appHeader->getTabsBar()->removeTab(tid);
    }

    if (m_activeTabId == tid) {
        QString firstId = m_tabStates.begin()->first;
        onTabSwitched(firstId);
        if (m_appHeader->getTabsBar()) {
            m_appHeader->getTabsBar()->setActiveTab(firstId);
        }
    }
    m_appHeader->showToast("Closed tab", "info");
}

void MainWindow::onTabRenamed(const QString& tid, const QString& newName) {
    auto it = m_tabStates.find(tid);
    if (it != m_tabStates.end()) {
        it->second.name = newName;
        m_appHeader->showToast(QString("Renamed to %1").arg(newName), "info");
    }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (!isMaximized() && !isFullScreen()) {
        if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress || event->type() == QEvent::HoverMove) {
            QPoint globalPos = QCursor::pos();
            QPoint localPos = mapFromGlobal(globalPos);

            const int edgeSide = 8;
            const int edgeTop = 4; // Top 4px for resize only, so header/titlebar has standard cursor
            const int edgeBottom = 8;

            int w = width();
            int h = height();

            bool inX = (localPos.x() >= -2 && localPos.x() <= w + 2);
            bool inY = (localPos.y() >= -2 && localPos.y() <= h + 2);

            if (inX && inY) {
                bool left = (localPos.x() <= edgeSide);
                bool right = (localPos.x() >= w - edgeSide);
                bool top = (localPos.y() <= edgeTop);
                bool bottom = (localPos.y() >= h - edgeBottom);

                if (left || right || top || bottom) {
                    updateBorderHover(true);

                    Qt::CursorShape cursorShape = Qt::ArrowCursor;
                    Qt::Edges edges;
                    int scDir = 0;

                    if (top && left) {
                        cursorShape = Qt::SizeFDiagCursor;
                        edges = Qt::TopEdge | Qt::LeftEdge;
                        scDir = 4;
                    } else if (top && right) {
                        cursorShape = Qt::SizeBDiagCursor;
                        edges = Qt::TopEdge | Qt::RightEdge;
                        scDir = 5;
                    } else if (bottom && left) {
                        cursorShape = Qt::SizeBDiagCursor;
                        edges = Qt::BottomEdge | Qt::LeftEdge;
                        scDir = 7;
                    } else if (bottom && right) {
                        cursorShape = Qt::SizeFDiagCursor;
                        edges = Qt::BottomEdge | Qt::RightEdge;
                        scDir = 8;
                    } else if (left) {
                        cursorShape = Qt::SizeHorCursor;
                        edges = Qt::LeftEdge;
                        scDir = 1;
                    } else if (right) {
                        cursorShape = Qt::SizeHorCursor;
                        edges = Qt::RightEdge;
                        scDir = 2;
                    } else if (top) {
                        cursorShape = Qt::SizeVerCursor;
                        edges = Qt::TopEdge;
                        scDir = 3;
                    } else if (bottom) {
                        cursorShape = Qt::SizeVerCursor;
                        edges = Qt::BottomEdge;
                        scDir = 6;
                    }

                    if (event->type() == QEvent::MouseButtonPress) {
                        auto* me = static_cast<QMouseEvent*>(event);
                        if (me->button() == Qt::LeftButton && scDir > 0) {
#ifdef _WIN32
                            ReleaseCapture();
                            SendMessage(reinterpret_cast<HWND>(winId()), WM_SYSCOMMAND, SC_SIZE + scDir, 0);
                            return true;
#else
                            if (windowHandle() && windowHandle()->startSystemResize(edges)) {
                                return true;
                            }
#endif
                        }
                    }

                    // Set resize cursor on hover
                    auto* widget = qobject_cast<QWidget*>(watched);
                    if (widget) {
                        widget->setCursor(cursorShape);
                    }
                    return false;
                } else {
                    if (m_isBorderHovered) {
                        updateBorderHover(false);
                    }
                    // If over header/titlebar area (y > edgeTop and y < 80), ensure arrow or appropriate child cursor
                    if (localPos.y() > edgeTop && localPos.y() < 80) {
                        auto* widget = qobject_cast<QWidget*>(watched);
                        if (widget && widget->cursor().shape() != Qt::PointingHandCursor && widget->cursor().shape() != Qt::IBeamCursor) {
                            widget->setCursor(Qt::ArrowCursor);
                        }
                    }
                }
            } else {
                if (m_isBorderHovered) {
                    updateBorderHover(false);
                }
            }
        } else if (event->type() == QEvent::Leave) {
            if (m_isBorderHovered) {
                updateBorderHover(false);
            }
        }
    }

    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_F12 || (event->modifiers() & Qt::ControlModifier && event->key() == Qt::Key_QuoteLeft)) {
        if (m_debugConsolePanel) {
            m_debugConsolePanel->toggleVisible();
            repositionOverlayPanels();
        }
        event->accept();
        return;
    }
    if ((event->modifiers() & Qt::ControlModifier && event->key() == Qt::Key_F) || event->key() == Qt::Key_F11) {
        toggleFullScreenMode();
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::updateBorderHover(bool hovered) {
    if (m_isBorderHovered == hovered) return;
    m_isBorderHovered = hovered;
    if (isMaximized() || isFullScreen()) {
        if (m_centralContainer) {
            m_centralContainer->setStyleSheet("#centralContainer { background-color: #0b0f17; border: none; border-radius: 0px; }");
        }
        return;
    }
    if (!m_centralContainer) return;
    if (hovered) {
        m_centralContainer->setStyleSheet(
            "#centralContainer {"
            "  background-color: #0b0f17;"
            "  border: 1.5px solid #00d2ff;"
            "  border-radius: 10px;"
            "}"
        );
    } else {
        m_centralContainer->setStyleSheet(
            "#centralContainer {"
            "  background-color: #0b0f17;"
            "  border: 1px solid #28374d;"
            "  border-radius: 10px;"
            "}"
        );
    }
}

bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#ifdef _WIN32
    if (eventType == "windows_generic_MSG") {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_GETMINMAXINFO) {
            MINMAXINFO* mmi = reinterpret_cast<MINMAXINFO*>(msg->lParam);
            mmi->ptMinTrackSize.x = 1020;
            mmi->ptMinTrackSize.y = 720;
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCHITTEST) {
            if (isMaximized() || isFullScreen()) {
                updateBorderHover(false);
                return false;
            }

            int x = GET_X_LPARAM(msg->lParam);
            int y = GET_Y_LPARAM(msg->lParam);

            QPoint localPos = mapFromGlobal(QPoint(x, y));
            const int edgeSide = 8;
            const int edgeTop = 4;
            const int edgeBottom = 8;

            bool left = (localPos.x() <= edgeSide);
            bool right = (localPos.x() >= width() - edgeSide);
            bool top = (localPos.y() <= edgeTop);
            bool bottom = (localPos.y() >= height() - edgeBottom);

            if (left || right || top || bottom) {
                updateBorderHover(true);
                if (top && left) { *result = HTTOPLEFT; return true; }
                if (top && right) { *result = HTTOPRIGHT; return true; }
                if (bottom && left) { *result = HTBOTTOMLEFT; return true; }
                if (bottom && right) { *result = HTBOTTOMRIGHT; return true; }
                if (left) { *result = HTLEFT; return true; }
                if (right) { *result = HTRIGHT; return true; }
                if (top) { *result = HTTOP; return true; }
                if (bottom) { *result = HTBOTTOM; return true; }
            } else {
                updateBorderHover(false);
            }
        } else if (msg->message == WM_NCMOUSELEAVE || msg->message == WM_MOUSELEAVE) {
            updateBorderHover(false);
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

} // namespace App
