#include "ViewControlsBar.h"
#include <QFrame>
#include <QPainter>
#include <cmath>

namespace UI {

ViewControlsBar::ViewControlsBar(QWidget* parent)
    : QWidget(parent, Qt::SubWindow | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground, true);
    setupUi();
}

void ViewControlsBar::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(15, 23, 42, 245));
    p.setPen(QPen(QColor(45, 55, 75, 220), 1));
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 10, 10);
}

void ViewControlsBar::setupUi() {
    setStyleSheet(
        "QPushButton {"
        "  background-color: #21293a;"
        "  border: 1px solid rgba(55, 68, 92, 0.55);"
        "  border-radius: 6px;"
        "  min-width: 30px;"
        "  max-width: 30px;"
        "  min-height: 30px;"
        "  max-height: 30px;"
        "  padding: 0px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #2d384e;"
        "  border: 1px solid #38bdf8;"
        "}"
        "QPushButton:checked {"
        "  background-color: #0284c7;"
        "  border: 1px solid #38bdf8;"
        "}"
        "QPushButton#trashBtn:hover {"
        "  background-color: rgba(239, 68, 68, 0.25);"
        "  border-color: #f87171;"
        "}"
        "QLabel#zoomBadge {"
        "  background-color: #21293a;"
        "  color: #cbd5e1;"
        "  border: 1px solid rgba(55, 68, 92, 0.55);"
        "  border-radius: 6px;"
        "  font-size: 11px;"
        "  font-weight: 700;"
        "  font-family: 'Segoe UI', monospace;"
        "  min-width: 38px;"
        "  max-width: 38px;"
        "  min-height: 28px;"
        "  max-height: 28px;"
        "}"
        "QSlider::groove:horizontal {"
        "  height: 4px;"
        "  background: rgba(45, 55, 75, 0.8);"
        "  border-radius: 2px;"
        "}"
        "QSlider::sub-page:horizontal {"
        "  background: #0284c7;"
        "  border-radius: 2px;"
        "}"
        "QSlider::handle:horizontal {"
        "  background: #0ea5e9;"
        "  border: 1px solid #38bdf8;"
        "  width: 12px;"
        "  height: 12px;"
        "  margin-top: -4px;"
        "  margin-bottom: -4px;"
        "  border-radius: 6px;"
        "}"
    );

    auto* rootLayout = new QHBoxLayout(this);
    rootLayout->setContentsMargins(5, 4, 5, 4);
    rootLayout->setSpacing(4);

    // 1. Collapse / Expand '<'
    m_collapseBtn = new QPushButton(this);
    m_collapseBtn->setIcon(VectorIcons::get(IconType::ChevronLeft, 14, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_collapseBtn->setIconSize(QSize(14, 14));
    m_collapseBtn->setToolTip("Collapse View Controls");
    m_collapseBtn->setCursor(Qt::PointingHandCursor);
    connect(m_collapseBtn, &QPushButton::clicked, this, [this]() {
        if (m_contentWidget) {
            bool willShow = !m_contentWidget->isVisible();
            m_contentWidget->setVisible(willShow);
            m_collapseBtn->setIcon(VectorIcons::get(willShow ? IconType::ChevronLeft : IconType::ChevronRight, 14, "#cbd5e1", "#ffffff", "#f1f5f9"));
            m_collapseBtn->setToolTip(willShow ? "Collapse View Controls" : "Expand View Controls");
            adjustSize();
            emit controlsBarToggled();
        }
    });
    rootLayout->addWidget(m_collapseBtn);

    // 2. Content Widget containing the rest of the controls
    m_contentWidget = new QWidget(this);
    m_contentWidget->setStyleSheet("background: transparent; border: none;");
    auto* contentLayout = new QHBoxLayout(m_contentWidget);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(4);

    // Preview button
    m_previewBtn = new QPushButton(m_contentWidget);
    m_previewBtn->setIcon(VectorIcons::get(IconType::Eye, 15, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_previewBtn->setIconSize(QSize(15, 15));
    m_previewBtn->setToolTip("Toggle Bottom Media Dock");
    m_previewBtn->setCursor(Qt::PointingHandCursor);
    connect(m_previewBtn, &QPushButton::clicked, this, &ViewControlsBar::previewToggled);
    contentLayout->addWidget(m_previewBtn);

    // Zoom Out (-)
    auto* zoomOutBtn = new QPushButton(m_contentWidget);
    zoomOutBtn->setIcon(VectorIcons::get(IconType::Search, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
    zoomOutBtn->setIconSize(QSize(14, 14));
    zoomOutBtn->setToolTip("Zoom Out (Ctrl -)");
    zoomOutBtn->setCursor(Qt::PointingHandCursor);
    connect(zoomOutBtn, &QPushButton::clicked, this, &ViewControlsBar::zoomOutRequested);
    contentLayout->addWidget(zoomOutBtn);

    // Zoom Slider
    m_zoomSlider = new QSlider(Qt::Horizontal, m_contentWidget);
    m_zoomSlider->setRange(10, 300); // 10% to 300%
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(64);
    m_zoomSlider->setToolTip("Zoom level");
    m_zoomSlider->setCursor(Qt::PointingHandCursor);
    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_isUpdatingSlider) return;
        float zoom = static_cast<float>(val) / 100.0f;
        m_zoomLabel->setText(QString("%1%").arg(val));
        emit zoomSliderChanged(zoom);
    });
    contentLayout->addWidget(m_zoomSlider);

    // Zoom Percentage Badge
    m_zoomLabel = new QLabel("100%", m_contentWidget);
    m_zoomLabel->setObjectName("zoomBadge");
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    m_zoomLabel->setCursor(Qt::PointingHandCursor);
    m_zoomLabel->setToolTip("Click to reset zoom to 100% (Ctrl 0)");
    connect(m_zoomLabel, &QLabel::linkActivated, this, &ViewControlsBar::resetZoomRequested);
    contentLayout->addWidget(m_zoomLabel);

    // Separator 1
    auto* sep1 = new QFrame(m_contentWidget);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setStyleSheet("background-color: rgba(55, 68, 92, 0.6); max-width: 1px; margin: 4px 1px;");
    contentLayout->addWidget(sep1);

    // Snap to Grid
    m_snapBtn = new QPushButton(m_contentWidget);
    m_snapBtn->setIcon(VectorIcons::get(IconType::GridDots, 15, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_snapBtn->setIconSize(QSize(15, 15));
    m_snapBtn->setToolTip("Toggle Snap to Grid (Shift G)");
    m_snapBtn->setCheckable(true);
    m_snapBtn->setChecked(true);
    m_snapBtn->setCursor(Qt::PointingHandCursor);
    connect(m_snapBtn, &QPushButton::toggled, this, &ViewControlsBar::snapToGridToggled);
    contentLayout->addWidget(m_snapBtn);

    // Center View / Frame All
    m_frameBtn = new QPushButton(m_contentWidget);
    m_frameBtn->setIcon(VectorIcons::get(IconType::Crosshair, 15, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_frameBtn->setIconSize(QSize(15, 15));
    m_frameBtn->setToolTip("Frame Selection / All (F)");
    m_frameBtn->setCursor(Qt::PointingHandCursor);
    connect(m_frameBtn, &QPushButton::clicked, this, &ViewControlsBar::frameViewRequested);
    contentLayout->addWidget(m_frameBtn);

    // Spline vs Orthogonal Wire
    m_wireGroup = new QButtonGroup(m_contentWidget);
    m_wireGroup->setExclusive(true);

    m_splineWireBtn = new QPushButton(m_contentWidget);
    m_splineWireBtn->setIcon(VectorIcons::get(IconType::SplineWire, 15, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_splineWireBtn->setIconSize(QSize(15, 15));
    m_splineWireBtn->setToolTip("Curved Spline Connections");
    m_splineWireBtn->setCheckable(true);
    m_splineWireBtn->setChecked(true);
    m_splineWireBtn->setCursor(Qt::PointingHandCursor);
    m_wireGroup->addButton(m_splineWireBtn);
    contentLayout->addWidget(m_splineWireBtn);

    m_orthoWireBtn = new QPushButton(m_contentWidget);
    m_orthoWireBtn->setIcon(VectorIcons::get(IconType::OrthogonalWire, 15, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_orthoWireBtn->setIconSize(QSize(15, 15));
    m_orthoWireBtn->setToolTip("Orthogonal / Stepped Connections");
    m_orthoWireBtn->setCheckable(true);
    m_orthoWireBtn->setCursor(Qt::PointingHandCursor);
    m_wireGroup->addButton(m_orthoWireBtn);
    contentLayout->addWidget(m_orthoWireBtn);

    connect(m_splineWireBtn, &QPushButton::clicked, this, [this]() {
        emit wireStyleToggled(false);
    });
    connect(m_orthoWireBtn, &QPushButton::clicked, this, [this]() {
        emit wireStyleToggled(true);
    });

    // Separator 2
    auto* sep2 = new QFrame(m_contentWidget);
    sep2->setFrameShape(QFrame::VLine);
    sep2->setStyleSheet("background-color: rgba(55, 68, 92, 0.6); max-width: 1px; margin: 4px 1px;");
    contentLayout->addWidget(sep2);

    // Clear / Trash Button
    m_clearBtn = new QPushButton(m_contentWidget);
    m_clearBtn->setObjectName("trashBtn");
    m_clearBtn->setIcon(VectorIcons::get(IconType::Trash, 15, "#cbd5e1", "#ffffff", "#f87171"));
    m_clearBtn->setIconSize(QSize(15, 15));
    m_clearBtn->setToolTip("Clear Canvas");
    m_clearBtn->setCursor(Qt::PointingHandCursor);
    connect(m_clearBtn, &QPushButton::clicked, this, &ViewControlsBar::clearCanvasRequested);
    contentLayout->addWidget(m_clearBtn);

    rootLayout->addWidget(m_contentWidget);
    adjustSize();
}

void ViewControlsBar::updateZoom(float zoom) {
    m_isUpdatingSlider = true;
    int val = static_cast<int>(std::round(zoom * 100.0f));
    m_zoomSlider->setValue(std::clamp(val, 10, 300));
    m_zoomLabel->setText(QString("%1%").arg(val));
    m_isUpdatingSlider = false;
}

} // namespace UI
