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

#include <optional>
#include <QJsonArray>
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
    connect(&Services::BatchImageService::instance(), &Services::BatchImageService::jobFinished, this,
            [this](const QString& id, bool) {
                for (const auto& job : Services::BatchImageService::instance().jobs()) {
                    if (job.id != id) continue;
                    QList<QPair<int, QString>> frames;
                    for (const auto& item : job.items)
                        if (!item.output.isEmpty()) frames.append({item.frame, item.output});
                    applyImageResults(job.document, job.nodeId, job.originToken, frames);
                    break;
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
        // Adds a catalog entry at a world position (canvas centre when none is given).
        const auto spawn = [this](const UI::CatalogEntry &entry, std::optional<Canvas::Point2D> at) {
            float w = static_cast<float>(m_canvasWidget->width());
            float h = static_cast<float>(m_canvasWidget->height());
            Canvas::Point2D centerWorld = at ? *at : m_canvasWidget->getCamera().screenToWorld(w * 0.5f, h * 0.5f, w, h);
            if (entry.workflowGroup) {
                if (m_canvasWidget->insertGroupPayload(entry.promptSnippet.toUtf8(), centerWorld))
                    m_appHeader->showToast(QString("Added group %1").arg(entry.title), "success");
                return;
            }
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
        };
        connect(dlg, &UI::CatalogModal::spawnPresetRequested, this,
                [spawn](const UI::CatalogEntry &entry) { spawn(entry, std::nullopt); });
        // Items dragged from the catalog and dropped on the canvas.
        connect(m_canvasWidget, &UI::CanvasWidget::catalogItemsDropped, dlg,
                [this, spawn](const QByteArray &payload, const QPointF &screenPos) {
                    const auto items = QJsonDocument::fromJson(payload).array();
                    float offset = 0.f;
                    for (const auto &value : items) {
                        const auto entry = UI::CatalogModal::entryFromJson(value.toObject());
                        auto world = m_canvasWidget->getCamera().screenToWorld(
                            float(screenPos.x()), float(screenPos.y()), float(m_canvasWidget->width()),
                            float(m_canvasWidget->height()));
                        world.x += offset;
                        world.y += offset;
                        spawn(entry, world);
                        offset += 40.f;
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
    if (!m_canvasWidget || !m_appHeader)
        return;
    const size_t total = m_canvasWidget->getScene().getTotalEntityCount();
    const size_t selected = m_canvasWidget->getScene().getSelectedCount();
    const QString entities = UI::I18n::text("Entities");
    const QString zoom = QString("%1: %2%").arg(UI::I18n::text("Zoom")).arg(qRound(m_canvasWidget->getCamera().getZoom() * 100.0f));
    const QString count = selected > 0 ? QString("%1: %2 (%3)").arg(entities).arg(total).arg(selected)
                                       : QString("%1: %2").arg(entities).arg(total);
    const QString tip = QString("%1: %2, %3: %4").arg(entities).arg(total).arg(UI::I18n::text("selected")).arg(selected);
    m_appHeader->setCanvasInfo(count + " • " + zoom, tip);
}
} // namespace App
