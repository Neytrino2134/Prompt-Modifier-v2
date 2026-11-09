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

void MainWindow::setupCanvasToolPanels() { // 1. Left Tools Panel (Floating on left)
    UI::ToolbarStyle::load();
    m_leftToolsPanel = new UI::LeftToolsPanel(m_canvasWidget);
    connect(m_leftToolsPanel, &UI::LeftToolsPanel::toolChanged, this, [this](UI::CanvasTool tool) {
        if (m_canvasWidget->getActiveTool() != tool) {
            m_canvasWidget->selectTool(tool);
        }
        QString toolName = "Edit";
        if (tool == UI::CanvasTool::Cutter)
            toolName = "Cutter";
        else if (tool == UI::CanvasTool::Selection)
            toolName = "Selection";
        else if (tool == UI::CanvasTool::Reroute)
            toolName = "Reroute";
        else if (tool == UI::CanvasTool::Arrow)
            toolName = "Arrow";
        else if (tool == UI::CanvasTool::Text)
            toolName = "Text";
        else if (tool == UI::CanvasTool::Rectangle)
            toolName = "Rectangle";
        setStatusMessage(QString("Tool: %1").arg(toolName));
        updateStatusInfo();
    });

    connect(m_canvasWidget, &UI::CanvasWidget::toolChanged, this, [this](UI::CanvasTool tool) {
        if (m_leftToolsPanel->getActiveTool() != tool) {
            m_leftToolsPanel->setActiveTool(tool);
        }
        m_viewControlsBar->setDollyZoomActive(tool == UI::CanvasTool::DollyZoom);
        QString toolName = "Edit";
        if (tool == UI::CanvasTool::Cutter)
            toolName = "Cutter";
        else if (tool == UI::CanvasTool::Selection)
            toolName = "Selection";
        else if (tool == UI::CanvasTool::Reroute)
            toolName = "Reroute";
        else if (tool == UI::CanvasTool::DollyZoom)
            toolName = "Dolly Zoom";
        else if (tool == UI::CanvasTool::Arrow)
            toolName = "Arrow";
        else if (tool == UI::CanvasTool::Text)
            toolName = "Text";
        else if (tool == UI::CanvasTool::Rectangle)
            toolName = "Rectangle";
        setStatusMessage(QString("Tool: %1").arg(toolName));
        updateStatusInfo();
    });

    // 2. Bottom-Left View Controls Bar (Floating bottom-left)
    m_viewControlsBar = new UI::ViewControlsBar(m_canvasWidget);
    connect(m_viewControlsBar, &UI::ViewControlsBar::zoomInRequested, this, &MainWindow::onZoomIn);
    connect(m_viewControlsBar, &UI::ViewControlsBar::zoomOutRequested, this, &MainWindow::onZoomOut);
    connect(m_viewControlsBar, &UI::ViewControlsBar::resetZoomRequested, this, &MainWindow::onResetZoom);
    connect(m_viewControlsBar, &UI::ViewControlsBar::resetCameraRequested, this, &MainWindow::onResetCamera);
    connect(m_viewControlsBar, &UI::ViewControlsBar::dollyZoomToggled, this, [this](bool active) {
        m_canvasWidget->selectTool(active ? UI::CanvasTool::DollyZoom : UI::CanvasTool::Edit);
    });
    connect(m_viewControlsBar, &UI::ViewControlsBar::frameViewRequested, this, &MainWindow::onFrameAll);
    connect(m_viewControlsBar, &UI::ViewControlsBar::saveProjectRequested, this, &MainWindow::onSaveProject);
    connect(m_viewControlsBar, &UI::ViewControlsBar::loadProjectRequested, this, &MainWindow::onOpenProject);
    connect(m_viewControlsBar, &UI::ViewControlsBar::clearCanvasRequested, this, &MainWindow::onClearCanvas);
    connect(m_viewControlsBar, &UI::ViewControlsBar::controlsBarToggled, this,
            &MainWindow::repositionOverlayPanels);
    connect(m_viewControlsBar, &UI::ViewControlsBar::previewToggled, this, [this]() {
        if (m_bottomMediaDock) {
            bool isVis = m_bottomMediaDock->isVisible();
            m_bottomMediaDock->setVisible(!isVis);
            repositionOverlayPanels();
            m_appHeader->showToast(isVis ? "Media dock hidden" : "Media dock visible", "info");
        }
    });

    connect(m_viewControlsBar, &UI::ViewControlsBar::snapToGridToggled, m_canvasWidget,
            &UI::CanvasWidget::setSnapToGrid);
    connect(m_viewControlsBar, &UI::ViewControlsBar::smartGuidesToggled, m_canvasWidget,
            &UI::CanvasWidget::setSmartGuidesEnabled);
    connect(m_viewControlsBar, &UI::ViewControlsBar::wireStyleChanged, m_canvasWidget,
            &UI::CanvasWidget::setWireStyle);

    connect(m_canvasWidget, &UI::CanvasWidget::snapToGridToggled, m_viewControlsBar,
            &UI::ViewControlsBar::setSnapToGrid);
    connect(m_canvasWidget, &UI::CanvasWidget::smartGuidesToggled, m_viewControlsBar,
            &UI::ViewControlsBar::setSmartGuides);
    connect(m_canvasWidget, &UI::CanvasWidget::wireStyleChanged, m_viewControlsBar,
            &UI::ViewControlsBar::setWireStyle);
    m_viewControlsBar->setWireStyle(m_canvasWidget->wireStyle());
    connect(m_canvasWidget, &UI::CanvasWidget::zoomChanged, this, [this](float z) {
        m_viewControlsBar->updateZoom(z);
        updateStatusInfo();
    });

    connect(m_viewControlsBar, &UI::ViewControlsBar::zoomSliderChanged, this, [this](float z) {
        m_canvasWidget->getCamera().setZoom(z);
        m_canvasWidget->update();
        updateStatusInfo();
    });
}

} // namespace App
