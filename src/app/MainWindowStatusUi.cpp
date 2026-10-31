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

void MainWindow::setupCanvasStatusHud() {
    m_canvasStatusHud = new UI::ToolPanelSurface(m_canvasWidget, 8.0f);
    m_canvasStatusHud->setObjectName("canvasStatusHud");
    m_canvasStatusHud->setProperty("glassOverlayPriority", -10);
    m_canvasStatusHud->setStyleSheet(
        "QLabel {color:#8395ad;font-size:11px;font-weight:500;background:transparent;border:none;}");
    m_canvasWidget->applyGlassSurface(m_canvasStatusHud, 8.0f);

    // Two rows: the message on top, entity count and zoom below. Labels hold already
    // localized text and opt out of the automatic translation pass (it rewrote the text on
    // every paint, which made the numbers flicker); fixed widths keep the panel from
    // resizing, and so from shifting, while values change.
    auto *hudRoot = new QHBoxLayout(m_canvasStatusHud);
    hudRoot->setContentsMargins(4, 4, 10, 4);
    hudRoot->setSpacing(4);
    // Leading chevron: collapses the panel to the right edge (and stays visible as a tab).
    auto *collapse = new QPushButton(m_canvasStatusHud);
    collapse->setObjectName("statusHudCollapse");
    collapse->setProperty("designIconOnly", true);
    collapse->setFixedSize(20, 34);
    collapse->setIconSize(QSize(12, 12));
    collapse->setCursor(Qt::PointingHandCursor);
    collapse->setFocusPolicy(Qt::NoFocus);
    collapse->setToolTip(UI::I18n::text("Collapse Status"));
    collapse->setStyleSheet("QPushButton {background:transparent;border:none;border-radius:6px;padding:0;}"
                            "QPushButton:hover {background:#1d4d65;}");
    hudRoot->addWidget(collapse);
    auto *hudLayout = new QVBoxLayout;
    hudLayout->setContentsMargins(0, 1, 0, 1);
    hudLayout->setSpacing(2);
    hudRoot->addLayout(hudLayout);

    m_statusLabel = new QLabel(UI::I18n::text("Ready"), m_canvasStatusHud);
    m_statusLabel->setProperty("i18nKeepText", true);
    m_statusLabel->setFixedWidth(190);
    m_statusLabel->setStyleSheet(
        "color: #38bdf8; font-weight: 600; background: transparent; border: none; font-size: 11px;");
    hudLayout->addWidget(m_statusLabel);

    auto *infoRow = new QHBoxLayout;
    infoRow->setContentsMargins(0, 0, 0, 0);
    infoRow->setSpacing(8);
    m_entityCountLabel = new QLabel(m_canvasStatusHud);
    m_zoomLabel = new QLabel(m_canvasStatusHud);
    for (auto *label : {m_entityCountLabel, m_zoomLabel})
        label->setProperty("i18nKeepText", true);
    const QFontMetrics metrics(m_entityCountLabel->font());
    m_entityCountLabel->setMinimumWidth(metrics.horizontalAdvance(UI::I18n::text("Entities") + ": 999 (99 " + UI::I18n::text("selected") + ")") + 6);
    m_zoomLabel->setMinimumWidth(metrics.horizontalAdvance(UI::I18n::text("Zoom") + ": 300%") + 2);
    auto *separator = new QLabel("•", m_canvasStatusHud);
    separator->setStyleSheet(
        "color: rgba(148, 163, 184, 0.35); background: transparent; border: none; font-size: 10px;");
    infoRow->addWidget(m_entityCountLabel);
    infoRow->addWidget(separator);
    infoRow->addWidget(m_zoomLabel);
    infoRow->addStretch(1);
    hudLayout->addLayout(infoRow);

    m_canvasStatusHud->adjustSize();
    m_canvasStatusHud->lower();  // sits behind the node dock and the other overlay panels
    m_canvasStatusHud->setProperty("slide", 0.0);
    m_canvasStatusHud->setProperty("collapsed", false);
    const auto updateChevron = [this, collapse] {
        const bool collapsed = m_canvasStatusHud->property("collapsed").toBool();
        collapse->setIcon(UI::VectorIcons::get(collapsed ? UI::IconType::ChevronLeft : UI::IconType::ChevronRight, 12,
                                               "#94a3b8", "#ffffff", "#f1f5f9"));
        collapse->setToolTip(UI::I18n::text(collapsed ? "Expand Status" : "Collapse Status"));
    };
    updateChevron();
    // Slide to the right edge and back; the panel is re-placed on every frame.
    auto *slide = new QVariantAnimation(m_canvasStatusHud);
    slide->setDuration(220);
    slide->setEasingCurve(QEasingCurve::InOutCubic);
    connect(slide, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_canvasStatusHud->setProperty("slide", value.toDouble());
        placeStatusHud();
    });
    connect(collapse, &QPushButton::clicked, this, [this, slide, updateChevron] {
        const bool collapse = !m_canvasStatusHud->property("collapsed").toBool();
        m_canvasStatusHud->setProperty("collapsed", collapse);
        slide->stop();
        slide->setStartValue(m_canvasStatusHud->property("slide").toDouble());
        slide->setEndValue(collapse ? 1.0 : 0.0);
        slide->start();
        updateChevron();
    });
    updateStatusInfo();

    connect(m_canvasWidget, &UI::CanvasWidget::statusMessageChanged, this, [this](const QString &msg) {
        m_statusLabel->setText(m_statusLabel->fontMetrics().elidedText(UI::I18n::text(msg), Qt::ElideRight, m_statusLabel->width()));
        m_statusLabel->setToolTip(msg);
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
