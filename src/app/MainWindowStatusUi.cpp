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

void MainWindow::setupCanvasStatusHud() {
    m_canvasStatusHud = new UI::ToolPanelSurface(m_canvasWidget, 8.0f);
    m_canvasStatusHud->setObjectName("canvasStatusHud");
    m_canvasStatusHud->setProperty("glassOverlayPriority", -10);
    m_canvasStatusHud->setStyleSheet(
        "QLabel {color:#8395ad;font-size:11px;font-weight:500;background:transparent;border:none;}");
    m_canvasWidget->applyGlassSurface(m_canvasStatusHud, 8.0f);

    auto *hudLayout = new QHBoxLayout(m_canvasStatusHud);
    hudLayout->setContentsMargins(10, 4, 10, 4);
    hudLayout->setSpacing(8);

    m_statusLabel = new QLabel("Ready", m_canvasStatusHud);
    m_statusLabel->setStyleSheet(
        "color: #38bdf8; font-weight: 600; background: transparent; border: none; font-size: 11px;");
    hudLayout->addWidget(m_statusLabel);

    auto *sep1 = new QLabel("•", m_canvasStatusHud);
    sep1->setStyleSheet(
        "color: rgba(148, 163, 184, 0.35); background: transparent; border: none; font-size: 10px;");
    hudLayout->addWidget(sep1);

    m_entityCountLabel = new QLabel("Entities: 0", m_canvasStatusHud);
    hudLayout->addWidget(m_entityCountLabel);

    auto *sep2 = new QLabel("•", m_canvasStatusHud);
    sep2->setStyleSheet(
        "color: rgba(148, 163, 184, 0.35); background: transparent; border: none; font-size: 10px;");
    hudLayout->addWidget(sep2);

    m_zoomLabel = new QLabel("Zoom: 100%", m_canvasStatusHud);
    hudLayout->addWidget(m_zoomLabel);

    m_canvasStatusHud->adjustSize();

    connect(m_canvasWidget, &UI::CanvasWidget::statusMessageChanged, this, [this](const QString &msg) {
        m_statusLabel->setText(msg);
        const auto text = msg.toLower();
        // File exports already publish a structured event with the exact saved path.
        if (!msg.startsWith("Saved image to:") && !msg.startsWith("Exported ") &&
            !text.startsWith("selected ") && !text.contains("drag ")) {
            const auto type = text.contains("failed") || text.contains("error") || text.contains("cannot") ||
                                      text.contains("не удалось")
                                  ? "error"
                              : text.contains("copied") || text.contains("completed") ? "success"
                                                                                      : "info";
            Services::Notifications::post(msg, type);
        }
        updateStatusInfo();
    });

    connect(m_canvasWidget, &UI::CanvasWidget::zoomChanged, this, [this](float zoom) {
        m_zoomLabel->setText(QString("Zoom: %1%").arg(static_cast<int>(zoom * 100.0f)));
        if (m_viewControlsBar)
            m_viewControlsBar->updateZoom(zoom);
        updateStatusInfo();
    });

    auto* statusRefresh=new QTimer(this);
    statusRefresh->setSingleShot(true);
    statusRefresh->setObjectName("Workspace.statusRefresh");
    connect(statusRefresh,&QTimer::timeout,this,&MainWindow::updateStatusInfo);
    m_canvasWidget->getScene().setOnSceneChanged([this,statusRefresh]() {
        // Bulk import changes the scene once per entity. Publish the final count
        // once on the next GUI turn instead of relaying out the HUD hundreds of times.
        if(!statusRefresh->isActive())statusRefresh->start(0);
        m_canvasWidget->update();
    });
}

} // namespace App
