#include "GenerationPanels.h"
#include "NotificationCenter.h"
#include "ToolPanelSurface.h"
#include "UnifiedMenuStyle.h"
#include "ShortcutRegistry.h"
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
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

void MainWindow::setupHeaderActions() {
    m_appHeader = new UI::AppHeader(m_canvasWidget);
    m_notifications = new UI::NotificationCenter(m_canvasWidget);
    m_notifications->setGpuEnabled(true);
    const QPointer<UI::NotificationCenter> notifications(m_notifications);
    m_canvasWidget->setNotificationProvider([notifications] {
        return notifications ? notifications->gpuOverlays() : std::vector<Rendering::NotificationOverlay>{};
    });
    m_appHeader->setProperty("glassBorderless", true);
    m_canvasWidget->applyGlassSurface(m_appHeader, 0.0f);
    connect(m_canvasWidget, &UI::CanvasWidget::frameStatsChanged, m_appHeader,
            [this](float fps, float frameMs) {
                m_appHeader->setFps(qRound(fps));
                if (auto *label = m_appHeader->findChild<QLabel *>("canvasFpsDisplay"))
                    label->setToolTip(
                        QString("Presented canvas frames / second (VSync)\nAverage: %1 ms; worst in last 0.5 "
                                "s: %2 ms\nGlass capture: %3 ms; copied: %4 KiB / frame")
                            .arg(frameMs, 0, 'f', 2)
                            .arg(m_canvasWidget->worstFrameTimeMs(), 0, 'f', 2)
                            .arg(m_canvasWidget->glassCaptureTimeMs(), 0, 'f', 2)
                            .arg(m_canvasWidget->glassReadbackBytes() / 1024));
            });
    m_appHeader->setAttribute(Qt::WA_StyledBackground, true);

    // 3. Custom Collapsible Menu Bar (positioned right below AppHeader / TabsBar)
    m_customMenuBar = new QMenuBar(m_appHeader);
    m_customMenuBar->installEventFilter(m_appHeader);
    m_customMenuBar->setStyleSheet("QMenuBar {"
                                   "  background-color: transparent;"
                                   "  color: #cbd5e1;"
                                   "  border: none;"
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
                                   "}");
    m_appHeader->layout()->addWidget(m_customMenuBar);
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

    auto openEditor = [this]() {
        if (!m_standaloneEditor) {
            m_standaloneEditor = new UI::ImageEditorModal(QString(), this);
            m_standaloneEditor->setAttribute(Qt::WA_DeleteOnClose);
            m_standaloneEditor->setModal(false);
            connect(m_standaloneEditor, &QDialog::accepted, this, [this]() {
                if (!m_standaloneEditor || !m_standaloneEditor->isApplied())
                    return;
                const QString path = m_standaloneEditor->outputPath();
                if (!path.isEmpty()) {
                    const auto center = m_canvasWidget->getCamera().getPosition();
                    m_canvasWidget->importImageFiles({path}, center);
                }
            });
        }
        m_standaloneEditor->show();
        m_standaloneEditor->raise();
        m_standaloneEditor->activateWindow();
    };
    connect(m_appHeader, &UI::AppHeader::imageEditorRequested, this, openEditor);
    connect(m_appHeader, &UI::AppHeader::clipboardHubRequested, this, &MainWindow::showClipboardHub);
    connect(m_appHeader, &UI::AppHeader::screenCaptureRequested, this, &MainWindow::startRegionScreenshot);

    // Connect AppHeader actions
    connect(m_appHeader, &UI::AppHeader::helpRequested, this, &MainWindow::onShowHelp);
    connect(m_appHeader, &UI::AppHeader::settingsRequested, this, [this]() {
        auto *dlg = findChild<UI::SettingsDialog *>("cachedPreferences", Qt::FindDirectChildrenOnly);
        if (!dlg) {
            dlg = new UI::SettingsDialog(this);
            dlg->setObjectName("cachedPreferences");
            dlg->setModal(false);
            connect(dlg, &UI::SettingsDialog::preferencesChanged, this, [this]() {
                if (m_trayManager)
                    m_trayManager->loadSettings();
                reloadAutosaveSettings();
                QTimer::singleShot(0, this, &MainWindow::repositionOverlayPanels);
            });
        } else if (!dlg->isVisible()) {
            dlg->refreshSettings();
        }
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });
    m_historyPanel = new UI::GenerationPanel(true, m_canvasWidget);
    m_taskPanel = new UI::GenerationPanel(false, m_canvasWidget);
    for (auto *panel : {m_historyPanel, m_taskPanel}) {
        m_canvasWidget->applyGlassSurface(panel, 10);
        connect(panel, &UI::GenerationPanel::closed, this,
                [this] { m_appHeader->setGenerationPanelState(false, false); });
    }
    connect(m_historyPanel, &UI::GenerationPanel::switchPanelRequested, this,
            [this] { toggleGenerationPanel(false); });
    connect(m_taskPanel, &UI::GenerationPanel::switchPanelRequested, this,
            [this] { toggleGenerationPanel(true); });
    connect(m_taskPanel, &UI::GenerationPanel::batchModeRequested, this, [this](bool enabled) {
        if (m_appHeader->isBatchMode() != enabled)
            QMetaObject::invokeMethod(m_appHeader, "onModePillClicked");
    });
    connect(
        m_historyPanel, &UI::GenerationPanel::restoreRequested, this,
        [this](const QString &path, const QString &prompt, const QJsonObject &recipe) {
            if (!QFile::exists(path)) {
                m_appHeader->showToast("History image file is missing", "error");
                return;
            }
            const auto center = m_canvasWidget->getCamera().getPosition();
            auto node = Canvas::NodeFactory::createImageEditorNode(m_canvasWidget->getScene().generateId(),
                                                                   center.x, center.y);
            node->setImagePathA(path.toStdString());
            node->setEditorInputImages({path.toStdString()});
            node->setContentText(prompt.toStdString());
            Services::restoreImageRecipe(*node, recipe);
            m_canvasWidget->getCommandHistory().executeCommand(std::make_unique<Commands::AddEntitiesCommand>(
                &m_canvasWidget->getScene(), std::vector<std::shared_ptr<Canvas::CanvasEntity>>{node}));
            m_canvasWidget->update();
        });
    connect(m_appHeader, &UI::AppHeader::historyRequested, this, [this] { toggleGenerationPanel(true); });
    connect(m_appHeader, &UI::AppHeader::taskQueueRequested, this, [this] { toggleGenerationPanel(false); });
    connect(m_appHeader, &UI::AppHeader::clearCacheRequested, this, [this]() {
        m_canvasWidget->getScene().clear();
        m_appHeader->showToast("Image cache cleared", "success");
    });
    connect(m_appHeader, &UI::AppHeader::batchModeToggled, this, [this](bool isBatch) {
        m_appHeader->showToast(
            isBatch ? "Switched to Batch API Mode (-50% Cost)" : "Switched to Realtime Direct Mode", "info");
    });
    connect(m_appHeader, &UI::AppHeader::statusLineToggleRequested, this,
            [this](bool) { repositionOverlayPanels(); });
    connect(m_appHeader, &UI::AppHeader::mainMenuToggleRequested, this, [this](bool isVisible) {
        if (m_customMenuBar) {
            m_customMenuBar->setVisible(isVisible);
            repositionOverlayPanels();
        }
    });
    connect(m_appHeader, &UI::AppHeader::fullscreenToggled, this, &MainWindow::toggleFullScreenMode);
    connect(m_appHeader, &UI::AppHeader::alwaysOnTopToggled, this, &MainWindow::setAlwaysOnTop);
    connect(m_appHeader, &UI::AppHeader::minimizeRequested, this, [this]() {
        if (m_trayManager && (m_trayManager->settings().minimizeAction == MinimizeAction::Tray ||
                              m_trayManager->settings().minimizeToTrayOnMinimize)) {
            hide();
        } else {
            showMinimized();
        }
    });
    connect(m_appHeader, &UI::AppHeader::maximizeRequested, this, [this]() {
        if (isMaximized())
            showNormal();
        else
            showMaximized();
    });
    connect(m_appHeader, &UI::AppHeader::closeRequested, this, &QWidget::close);
    connect(m_appHeader, &UI::AppHeader::homeRequested, this, [this]() {
        UI::WelcomeScreenDialog dlg(this);
        if (dlg.exec() == QDialog::Accepted && dlg.isTemplateSelected()) {
            auto tmpl = dlg.getSelectedTemplate();
            auto &scene = m_canvasWidget->getScene();
            scene.clear();
            if (tmpl == UI::QuickTemplate::CyberpunkScene) {
                auto tNode = Canvas::NodeFactory::createTextInputNode(
                    scene.generateId(), -460.0f, -80.0f,
                    "cyberpunk samurai with glowing katana, neon city rain reflections, 8k resolution");
                auto eNode = Canvas::NodeFactory::createImageEditorNode(scene.generateId(), -120.0f, -170.0f);
                auto oNode = Canvas::NodeFactory::createImageOutputNode(scene.generateId(), 320.0f, -140.0f);
                scene.addEntity(tNode);
                scene.addEntity(eNode);
                scene.addEntity(oNode);
                scene.addConnection(tNode->getId(), "out_text", eNode->getId(), "in_prompt",
                                    Canvas::PortDataType::Text);
                scene.addConnection(eNode->getId(), "out_image", oNode->getId(), "in_ref_image",
                                    Canvas::PortDataType::Image);
            } else if (tmpl == UI::QuickTemplate::CharacterConceptSheet) {
                auto cNode =
                    Canvas::NodeFactory::createCharacterCardNode(scene.generateId(), -460.0f, -100.0f);
                auto aNode =
                    Canvas::NodeFactory::createCharacterAnalyzerNode(scene.generateId(), -120.0f, -100.0f);
                auto gNode =
                    Canvas::NodeFactory::createCharacterGeneratorNode(scene.generateId(), 240.0f, -100.0f);
                scene.addEntity(cNode);
                scene.addEntity(aNode);
                scene.addEntity(gNode);
                scene.addConnection(cNode->getId(), "out_char_data", aNode->getId(), "in_char_data",
                                    Canvas::PortDataType::Text);
                scene.addConnection(aNode->getId(), "out_char_data", gNode->getId(), "in_char_data",
                                    Canvas::PortDataType::Text);
            } else if (tmpl == UI::QuickTemplate::ImageInpaintingWorkflow) {
                auto inNode = Canvas::NodeFactory::createImageInputNode(scene.generateId(), -460.0f, -100.0f);
                auto edNode =
                    Canvas::NodeFactory::createImageEditorNode(scene.generateId(), -120.0f, -170.0f);
                auto outNode =
                    Canvas::NodeFactory::createImageOutputNode(scene.generateId(), 320.0f, -140.0f);
                scene.addEntity(inNode);
                scene.addEntity(edNode);
                scene.addEntity(outNode);
                scene.addConnection(inNode->getId(), "out_image", edNode->getId(), "in_base_image",
                                    Canvas::PortDataType::Image);
                scene.addConnection(edNode->getId(), "out_image", outNode->getId(), "in_ref_image",
                                    Canvas::PortDataType::Image);
            } else {
                auto pNode =
                    Canvas::NodeFactory::createPromptProcessorNode(scene.generateId(), -460.0f, -100.0f);
                auto sNode = Canvas::NodeFactory::createImageSequenceGeneratorNode(scene.generateId(),
                                                                                   -120.0f, -120.0f);
                auto vNode = Canvas::NodeFactory::createVideoOutputNode(scene.generateId(), 260.0f, -120.0f);
                scene.addEntity(pNode);
                scene.addEntity(sNode);
                scene.addEntity(vNode);
                scene.addConnection(pNode->getId(), "out_enhanced_prompt", sNode->getId(), "in_base_prompt",
                                    Canvas::PortDataType::Text);
                scene.addConnection(sNode->getId(), "out_sequence", vNode->getId(), "in_video_prompt",
                                    Canvas::PortDataType::Text);
            }
            onFrameAll();
            m_appHeader->showToast("Template loaded into canvas!", "success");
        }
    });
    connect(m_appHeader, &UI::AppHeader::resetCanvasRequested, this, &MainWindow::onResetZoom);
    connect(m_appHeader, &UI::AppHeader::clearCanvasRequested, this, &MainWindow::onClearCanvas);
    connect(m_appHeader, &UI::AppHeader::undoRequested, m_canvasWidget, &UI::CanvasWidget::undoAction);
    connect(m_appHeader, &UI::AppHeader::redoRequested, m_canvasWidget, &UI::CanvasWidget::redoAction);
    connect(m_canvasWidget, &UI::CanvasWidget::historyAvailabilityChanged, m_appHeader,
            &UI::AppHeader::setHistoryAvailability);
    m_appHeader->setHistoryAvailability(m_canvasWidget->getCommandHistory().canUndo(),
                                        m_canvasWidget->getCommandHistory().canRedo());
    connect(m_appHeader, &UI::AppHeader::pollBatchRequested, this,
            [this]() { m_appHeader->showToast("Polling server for batch results...", "info"); });
    connect(m_appHeader, &UI::AppHeader::debugConsoleRequested, this, [this]() {
        if (m_debugConsolePanel) {
            m_debugConsolePanel->toggleVisible();
            repositionOverlayPanels();
        }
    });

    auto *appInstance = qobject_cast<App::Application *>(qApp);
    if (appInstance) {
        connect(appInstance, &App::Application::fontChanged, this, [this](const QString &, float) {
            if (m_canvasWidget) {
                m_canvasWidget->refreshAllNodes();
            }
        });
    }
}

} // namespace App
