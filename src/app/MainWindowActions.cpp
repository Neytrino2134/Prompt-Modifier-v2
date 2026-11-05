#include "ConfirmDialog.h"
#include "services/StoragePaths.h"
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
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

void MainWindow::onImportImages() {
    QStringList files = QFileDialog::getOpenFileNames(
        this, "Import Images", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
        "Image Files (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tiff *.svg);;All Files (*.*)");

    if (!files.isEmpty()) {
        Canvas::Point2D center = m_canvasWidget->getCamera().getPosition();
        m_canvasWidget->importImageFiles(files, center);
    }
}

void MainWindow::onClearCanvas() {
    if (UI::confirmAction(this, UI::I18n::text("Clear canvas"),
                          UI::I18n::text("Remove all objects from the canvas? This cannot be undone."),
                          UI::I18n::text("Clear"))) {
        m_canvasWidget->getScene().clear();
        m_canvasWidget->getCommandHistory().clear();
        setStatusMessage("Canvas cleared.");
        updateStatusInfo();
    }
}

void MainWindow::onFrameAll() {
    m_canvasWidget->frameSelectionOrAll();
    updateStatusInfo();
}

void MainWindow::onResetZoom() {
    m_canvasWidget->getCamera().setZoom(1.0f);
    m_canvasWidget->update();
    emit m_canvasWidget->zoomChanged(1.0f);
    updateStatusInfo();
}

void MainWindow::onResetCamera() {
    m_canvasWidget->getCamera().setPosition(0.0f, 0.0f);
    onResetZoom();
}

void MainWindow::onZoomIn() {
    float cur = m_canvasWidget->getCamera().getZoom();
    float nextZoom = std::clamp(cur * 1.15f, 0.10f, 3.00f);
    m_canvasWidget->getCamera().setZoom(nextZoom);
    m_canvasWidget->update();
    emit m_canvasWidget->zoomChanged(nextZoom);
    updateStatusInfo();
}

void MainWindow::onZoomOut() {
    float cur = m_canvasWidget->getCamera().getZoom();
    float nextZoom = std::clamp(cur / 1.15f, 0.10f, 3.00f);
    m_canvasWidget->getCamera().setZoom(nextZoom);
    m_canvasWidget->update();
    emit m_canvasWidget->zoomChanged(nextZoom);
    updateStatusInfo();
}

void MainWindow::onSpawnBenchmark(int count) {
    m_canvasWidget->spawnBenchmarkGrid(count);
    updateStatusInfo();
}

void MainWindow::onOpenApiKeySettings() {
    auto *dlg = new UI::ApiKeyDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(false);
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void MainWindow::onShowHelp() {
    auto *dlg = new UI::HelpModal(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(false);
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void MainWindow::onExportCanvasImage() {
    QString path = QFileDialog::getSaveFileName(
        this, "Export Canvas to High-Res Image",
        QDir(Services::StoragePaths::directory(Services::StoragePaths::Category::Images))
            .filePath("canvas_export.png"),
        "PNG Image (*.png);;JPEG Image (*.jpg *.jpeg)");
    if (!path.isEmpty()) {
        m_canvasWidget->exportCanvasToImage(path);
    }
}

} // namespace App
