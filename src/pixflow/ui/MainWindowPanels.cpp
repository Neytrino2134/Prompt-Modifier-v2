#include "app/ShortcutRegistry.h"
#include "services/StoragePaths.h"
#include "MainWindow.h"
#include "../platform/windows/WindowsPlatform.h"
#include "../capture/ScreenCaptureEngine.h"
#include "../clipboard/ClipboardManager.h"
#include "../clipboard/ClipboardHistory.h"
#include "../viewer/ViewerManager.h"
#include "../selection/SelectionOps.h"
#include "../storage/ProjectSerializer.h"
#include "../hotkeys/HotkeyManager.h"
#include "../hotkeys/BlenderContextMenu.h"
#include "../hotkeys/QuickFavoritesPopup.h"
#include "ClipboardHistoryDialog.h"
#include "RecentCapturesDialog.h"
#include "KeymapWidget.h"
#include <QDialog>

#include <QMenuBar>
#include <QMenu>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QDockWidget>
#include <QTabWidget>
#include <QFileDialog>
#include <QColorDialog>
#include <QMessageBox>
#include <QCloseEvent>
#include <QApplication>
#include <QScreen>
#include <QSettings>
#include <QPainter>
#include <QPainterPath>
#include <QKeyEvent>
#include <windows.h>
#include <windowsx.h>

#include "EditorToolButtons.h"

namespace QuickCanvas {

void MainWindow::setupCentralCanvas() {
    m_canvasWidget = new CanvasWidget(&m_toolManager, this);
    setCentralWidget(m_canvasWidget);

    m_floatingQuickToolbar = new FloatingQuickToolbar(m_canvasWidget);
    m_floatingQuickToolbar->hide();

    connect(m_floatingQuickToolbar, &FloatingQuickToolbar::extractLayerRequested, this,
            &MainWindow::extractSelectionToLayer);
    connect(m_floatingQuickToolbar, &FloatingQuickToolbar::copyRequested, this, &MainWindow::copyMerged);
    connect(m_floatingQuickToolbar, &FloatingQuickToolbar::cutRequested, this,
            &MainWindow::cutSelectionToLayer);
    connect(m_floatingQuickToolbar, &FloatingQuickToolbar::deleteRequested, this,
            &MainWindow::deleteSelection);

    connect(m_canvasWidget, &CanvasWidget::zoomChanged, this, [this](double zoom) {
        m_zoomLabel->setText(QString("%1%").arg(static_cast<int>(zoom * 100)));
        m_zoomSlider->blockSignals(true);
        m_zoomSlider->setValue(static_cast<int>(zoom * 100));
        m_zoomSlider->blockSignals(false);
    });

    connect(m_canvasWidget, &CanvasWidget::mousePositionChanged, this, [this](const QPoint &pt) {
        m_coordLabel->setText(QString("X: %1  Y: %2").arg(pt.x()).arg(pt.y()));
    });

    connect(
        &m_docManager, &DocumentManager::activeDocumentChanged, this, [this](std::shared_ptr<Document> doc) {
            disconnect(m_selectionConnection);
            m_floatingQuickToolbar->hide();
            if (doc) {
                m_selectionConnection = connect(doc.get(), &Document::contentChanged, this, [this, doc]() {
                    if (!doc->getSelectionMask().isEmpty()) {
                        QRect r = doc->getSelectionMask().getBoundingRect();
                        QPoint screenPos = m_canvasWidget->docToScreen(QPointF(r.center().x(), r.top()));
                        m_floatingQuickToolbar->move(screenPos.x() - m_floatingQuickToolbar->width() / 2,
                                                     screenPos.y() - 45);
                        m_floatingQuickToolbar->show();
                    } else {
                        m_floatingQuickToolbar->hide();
                    }
                });
            } else {
                m_floatingQuickToolbar->hide();
            }
        });
}

void MainWindow::setupRightDock() {
    auto *dock = new QDockWidget(this);
    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    dock->setTitleBarWidget(new QWidget());
    dock->setStyleSheet("QDockWidget { border: none; background-color: #0E131F; }");

    auto *rightTabs = new QTabWidget(dock);
    rightTabs->setFixedWidth(340);
    rightTabs->setStyleSheet("QTabWidget::pane { border-left: 1px solid #1E2738; background-color: #0E131F; }"
                             "QTabBar::tab { background: #0B0E14; color: #94A3B8; padding: 6px 14px; border: "
                             "1px solid #1E2738; border-bottom: none; }"
                             "QTabBar::tab:selected { background: #0E131F; color: #38BDF8; font-weight: "
                             "bold; border-color: #38BDF8; }");

    m_layersPanel = new LayersPanel(this);
    m_propertiesPanel = new PropertiesPanel(this);

    rightTabs->addTab(m_layersPanel, "Слои");
    rightTabs->addTab(m_propertiesPanel, "Свойства");

    dock->setWidget(rightTabs);
    addDockWidget(Qt::RightDockWidgetArea, dock);
}

void MainWindow::setupStatusBar() {
    auto *bar = statusBar();
    bar->setStyleSheet(
        "background-color: #0B0E14; border-top: 1px solid #1E2738; color: #94A3B8; font-size: 11px;");

    m_dimensionLabel = new QLabel("0 × 0 px", this);
    m_dimensionLabel->setStyleSheet("color: #94A3B8; padding-left: 8px; font-weight: 500;");
    bar->addWidget(m_dimensionLabel);

    m_coordLabel = new QLabel("X: 0  Y: 0", this);
    m_coordLabel->setStyleSheet("color: #64748B; padding-left: 14px;");
    bar->addWidget(m_coordLabel);

    auto *rightStatusWidget = new QWidget(this);
    rightStatusWidget->setStyleSheet("background: transparent;");
    auto *rightLayout = new QHBoxLayout(rightStatusWidget);
    rightLayout->setContentsMargins(0, 0, 8, 0);
    rightLayout->setSpacing(10);

    m_zoomLabel = new QLabel("100%", this);
    m_zoomLabel->setFixedWidth(44);
    m_zoomLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_zoomLabel->setStyleSheet("color: #38BDF8; font-weight: bold;");

    m_zoomSlider = new QSlider(Qt::Horizontal, this);
    m_zoomSlider->setRange(10, 1000);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(110);

    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_canvasWidget) {
            m_canvasWidget->setZoom(val / 100.0);
        }
    });

    m_actualSizeBtn = new QPushButton("100%", this);
    m_actualSizeBtn->setFixedSize(54, 24);
    m_actualSizeBtn->setCursor(Qt::PointingHandCursor);
    m_actualSizeBtn->setStyleSheet(
        "QPushButton { background: #121824; border: 1px solid #1F293D; border-radius: 4px; color: #CBD5E1; "
        "font-size: 11px; }"
        "QPushButton:hover { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }");
    connect(m_actualSizeBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvasWidget)
            m_canvasWidget->zoomToActual();
    });

    m_fitBtn = new QPushButton("Поместить в окно", this);
    m_fitBtn->setFixedSize(130, 24);
    m_fitBtn->setCursor(Qt::PointingHandCursor);
    m_fitBtn->setStyleSheet(
        "QPushButton { background: #121824; border: 1px solid #1F293D; border-radius: 4px; color: #CBD5E1; "
        "font-size: 11px; padding: 0 8px; }"
        "QPushButton:hover { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }");
    connect(m_fitBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvasWidget)
            m_canvasWidget->zoomToFit();
    });

    rightLayout->addWidget(m_zoomLabel);
    rightLayout->addWidget(m_zoomSlider);
    rightLayout->addWidget(m_actualSizeBtn);
    rightLayout->addWidget(m_fitBtn);

    bar->addPermanentWidget(rightStatusWidget);
}

} // namespace QuickCanvas
