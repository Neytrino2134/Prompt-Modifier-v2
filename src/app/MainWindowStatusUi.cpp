#include "GenerationPanels.h"
#include "Localization.h"
#include "VectorIcons.h"
#include <QPushButton>
#include <QVariantAnimation>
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

// Canvas status (message, entity count, zoom) lives in the app header; nothing is drawn on the canvas.
void MainWindow::setStatusMessage(const QString &message) {
    if (m_appHeader)
        m_appHeader->setCanvasMessage(message);
}

void MainWindow::setupCanvasStatusHud() {
    updateStatusInfo();

    connect(m_canvasWidget, &UI::CanvasWidget::statusMessageChanged, this, [this](const QString &msg) {
        setStatusMessage(msg);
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
