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

namespace UI {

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

} // namespace UI
