#include "debug/IdleCpuProfiler.h"
#include "GenerationPanels.h"
#include "Localization.h"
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

void MainWindow::setupUI() {
    // Fill the window behind the rounded container: DWM rounds the window corner
    // and the pixels between the two curves must not show a light background.
    setAutoFillBackground(true);
    {auto palette=this->palette();palette.setColor(QPalette::Window,QColor("#0b0f17"));setPalette(palette);}
    m_centralContainer = new QWidget(this);
    m_centralContainer->setObjectName("centralContainer");
    m_centralContainer->setAttribute(Qt::WA_StyledBackground, true);
    m_centralContainer->setStyleSheet("#centralContainer {"
                                      "  background-color: #0b0f17;"
                                      "  border: none;"
                                      "  border-radius: 0px;"
                                      "}");

    // 1. Direct3D 11 Infinite Canvas Widget
    m_canvasWidget = new UI::CanvasWidget(m_centralContainer);
    UI::UnifiedMenuStyle::instance().setSurfaceProvider(
        [canvas = QPointer<UI::CanvasWidget>(m_canvasWidget)](QMenu *menu) {
            if (canvas)
                canvas->applyGlassSurface(menu, UI::UnifiedMenuStyle::radius);
        });
    UI::UnifiedMenuStyle::instance().setBackdropRefresh(
        [canvas = QPointer<UI::CanvasWidget>(m_canvasWidget)](QMenu *menu) {
            if (canvas) canvas->refreshGlassSurface(menu);
        });
    connect(m_canvasWidget, &UI::CanvasWidget::imageResultReady, this, &MainWindow::applyImageResult);
    connect(&Services::GenerationQueue::instance(), &Services::GenerationQueue::changed, this, [this] {
        restoreActiveGenerationState();
        m_canvasWidget->update();
    });
    connect(&Services::BatchImageService::instance(), &Services::BatchImageService::storageError, this,
            [this](const QString &message) {
                statusBar()->showMessage(message, 15000);
                if (m_appHeader)
                    m_appHeader->showToast(message, "error");
            });
    connect(&Services::BatchImageService::instance(), &Services::BatchImageService::changed, this, [this] {
        restoreActiveGenerationState();
        m_canvasWidget->update();
    });
    connect(&Services::BatchImageService::instance(), &Services::BatchImageService::itemFinished, this,
            [this](const QString &id, int frame, const QString &path, const QString &) {
                if (path.isEmpty())
                    return;
                for (const auto &job : Services::BatchImageService::instance().jobs())
                    if (job.id == id) {
                        applyImageResult(job.document, job.nodeId, frame, path, job.originToken);
                        return;
                    }
            });
    // 2. App Header (Solid Dark Slate Header across the top)
    setupHeaderActions();
    setupCanvasToolPanels();
    setupCanvasDocks();
    setupCanvasStatusHud();
}

void MainWindow::toggleCatalog() {
    if (!m_catalogModal) {
        auto *dlg = new UI::CatalogModal(this);
        m_catalogModal = dlg;
        dlg->setModal(false);
        dlg->installEventFilter(this);
        auto *action = new QAction("Show / Hide Catalog", dlg);
        action->setShortcut(QKeySequence("Ctrl+Space"));
        dlg->addAction(action);
        connect(action, &QAction::triggered, this, &MainWindow::toggleCatalog);
        UI::ShortcutRegistry::instance().bind(action, "app.catalog", "Общие");
        connect(dlg, &UI::CatalogModal::spawnPresetRequested, this, [this](const UI::CatalogEntry &entry) {
            float w = static_cast<float>(m_canvasWidget->width());
            float h = static_cast<float>(m_canvasWidget->height());
            Canvas::Point2D centerWorld = m_canvasWidget->getCamera().screenToWorld(w * 0.5f, h * 0.5f, w, h);
            auto node =
                Canvas::NodeFactory::createNode(entry.defaultKind, m_canvasWidget->getScene().generateId(),
                                                centerWorld.x, centerWorld.y, entry.title.toStdString());
            if (node) {
                if (!entry.promptSnippet.isEmpty())
                    node->setContentText(entry.promptSnippet.toStdString());
                if (!entry.filePath.isEmpty()) {
                    if (entry.defaultKind == Canvas::NodeKind::ImageInput)
                        node->setImagePathA(entry.filePath.toStdString());
                    else
                        node->setContentText(entry.filePath.toStdString());
                }
                m_canvasWidget->getScene().clearSelection();
                node->setSelected(true);
                std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {node};
                m_canvasWidget->getCommandHistory().executeCommand(
                    std::make_unique<Commands::AddEntitiesCommand>(&m_canvasWidget->getScene(),
                                                                   std::move(ents)));
                m_appHeader->showToast(QString("Spawned %1").arg(entry.title), "success");
            }
        });
    }
    if (m_catalogModal->isVisible())
        m_catalogModal->hide();
    else {
        m_catalogModal->show();
        m_catalogModal->raise();
        m_catalogModal->activateWindow();
    }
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

    qApp->setStyleSheet("QToolTip {"
                        "  background-color: #171f2c;"
                        "  color: #f1f5f9;"
                        "  border: 1px solid #334155;"
                        "  border-radius: 7px;"
                        "  padding: 6px 10px;"
                        "  font-size: 11px;"
                        "  font-weight: 500;"
                        "}");
}

void MainWindow::updateStatusInfo() {
    PM_CPU_SCOPE("MainWindow::updateStatusInfo");
    if (!m_canvasWidget)
        return;
    size_t total = m_canvasWidget->getScene().getTotalEntityCount();
    size_t selected = m_canvasWidget->getScene().getSelectedCount();

    bool textChanged = false;
    if (m_entityCountLabel) {
        const QString entities = UI::I18n::text("Entities");
        const QString text = selected > 0 ? QString("%1: %2 (%3 %4)").arg(entities).arg(total).arg(selected).arg(UI::I18n::text("selected"))
                                          : QString("%1: %2").arg(entities).arg(total);
        if (m_entityCountLabel->text() != text) {
            m_entityCountLabel->setText(text);
            textChanged = true;
        }
    }
    if (m_zoomLabel) {
        const QString text = QString("%1: %2%").arg(UI::I18n::text("Zoom")).arg(qRound(m_canvasWidget->getCamera().getZoom() * 100.0f));
        if (m_zoomLabel->text() != text) {
            m_zoomLabel->setText(text);
            textChanged = true;
        }
    }

    if (m_canvasStatusHud) {
        if (textChanged || m_canvasStatusHud->size() != m_canvasStatusHud->sizeHint())
            m_canvasStatusHud->adjustSize();
        placeStatusHud();
    }
}

// Bottom-right corner of the canvas. It slides out to the right edge when collapsed and
// lifts above the node dock when the two would overlap; the dock stays on top of it.
void MainWindow::placeStatusHud() {
    if (!m_canvasStatusHud || !m_canvasWidget)
        return;
    const int canvasW = m_canvasWidget->width(), canvasH = m_canvasWidget->height();
    const int hudW = m_canvasStatusHud->width(), hudH = m_canvasStatusHud->height();
    const int margin = 16;
    int x = canvasW - hudW - margin;
    int y = canvasH - hudH - margin;
    if (m_bottomNodeDock)
        for (QWidget *dock : {m_bottomNodeDock->getTopPillWidget(), m_bottomNodeDock->getMainDockWidget()})
            if (dock && dock->isVisible() && QRect(x, y, hudW, hudH).intersects(dock->geometry().adjusted(0, -4, 0, 0)))
                y = std::min(y, dock->y() - hudH - 8);
    y = std::max(margin, y);
    const double slide = m_canvasStatusHud->property("slide").toDouble();
    const int collapsedX = canvasW - 30;  // only the chevron tab stays visible
    x = int(x + (collapsedX - x) * slide);
    const QPoint target(x, y);
    if (m_canvasStatusHud->pos() != target)
        m_canvasStatusHud->move(target);
}

} // namespace App
