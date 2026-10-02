#include "ViewControlsBar.h"
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <cmath>

namespace UI {

ViewControlsBar::ViewControlsBar(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void ViewControlsBar::setupUi() {
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("ViewControlsBar");
    setStyleSheet(
        "QWidget#ViewControlsBar {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #151e2d, stop:0.5 #101723, stop:1 #0c121c);"
        "  border: 1px solid #263348;"
        "  border-top: 1px solid #3d506d;"
        "  border-radius: 10px;"
        "}"
        "QPushButton {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #1e2a3c, stop:1 #141c29);"
        "  border: 1px solid #28374d;"
        "  border-top: 1px solid #3d5272;"
        "  border-radius: 6px;"
        "  min-width: 28px;"
        "  max-width: 28px;"
        "  min-height: 28px;"
        "  max-height: 28px;"
        "  padding: 0px;"
        "}"
        "QPushButton:hover {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #283952, stop:1 #1b2637);"
        "  border: 1px solid #38bdf8;"
        "  border-top: 1px solid #7dd3fc;"
        "}"
        "QPushButton:checked {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #0284c7, stop:1 #0369a1);"
        "  border: 1px solid #38bdf8;"
        "  border-top: 1px solid #7dd3fc;"
        "}"
        "QPushButton#trashBtn:hover {"
        "  background-color: rgba(239, 68, 68, 0.35);"
        "  border-color: #f87171;"
        "}"
        "QLabel#zoomBadge {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #1e2a3c, stop:1 #141c29);"
        "  color: #f1f5f9;"
        "  border: 1px solid #28374d;"
        "  border-top: 1px solid #3d5272;"
        "  border-radius: 6px;"
        "  font-size: 11px;"
        "  font-weight: 700;"
        "  font-family: 'Segoe UI', monospace;"
        "  min-width: 38px;"
        "  max-width: 38px;"
        "  min-height: 26px;"
        "  max-height: 26px;"
        "}"
        "QSlider::groove:horizontal {"
        "  height: 4px;"
        "  background: rgba(255, 255, 255, 0.12);"
        "  border-radius: 2px;"
        "}"
        "QSlider::sub-page:horizontal {"
        "  background: #0284c7;"
        "  border-radius: 2px;"
        "}"
        "QSlider::handle:horizontal {"
        "  background: #0ea5e9;"
        "  border: 1.5px solid #38bdf8;"
        "  width: 14px;"
        "  height: 14px;"
        "  margin-top: -5px;"
        "  margin-bottom: -5px;"
        "  border-radius: 7px;"
        "}"
    );

    auto* shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(28);
    shadow->setColor(QColor(0, 0, 0, 180));
    shadow->setOffset(0, 6);
    setGraphicsEffect(shadow);

    auto* rootLayout = new QHBoxLayout(this);
    rootLayout->setContentsMargins(4, 4, 4, 4);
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

    // Reset Camera Position (Eye button)
    m_resetCameraBtn = new QPushButton(m_contentWidget);
    m_resetCameraBtn->setIcon(VectorIcons::get(IconType::Eye, 15, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_resetCameraBtn->setIconSize(QSize(15, 15));
    m_resetCameraBtn->setToolTip("Reset Camera Position");
    m_resetCameraBtn->setCursor(Qt::PointingHandCursor);
    connect(m_resetCameraBtn, &QPushButton::clicked, this, &ViewControlsBar::resetCameraRequested);
    contentLayout->addWidget(m_resetCameraBtn);

    // Zoom Out (-)
    auto* zoomOutBtn = new QPushButton(m_contentWidget);
    zoomOutBtn->setIcon(VectorIcons::get(IconType::Search, 13, "#94a3b8", "#ffffff", "#f1f5f9"));
    zoomOutBtn->setIconSize(QSize(13, 13));
    zoomOutBtn->setToolTip("Zoom Out (Ctrl -)");
    zoomOutBtn->setCursor(Qt::PointingHandCursor);
    connect(zoomOutBtn, &QPushButton::clicked, this, &ViewControlsBar::zoomOutRequested);
    contentLayout->addWidget(zoomOutBtn);

    // Zoom Slider
    m_zoomSlider = new QSlider(Qt::Horizontal, m_contentWidget);
    m_zoomSlider->setRange(10, 300); // 10% to 300%
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(60);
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
    sep1->setFrameShape(QFrame::NoFrame);
    sep1->setStyleSheet("background-color: #26354a; max-width: 1px; min-width: 1px; margin: 3px 2px; border: none;");
    contentLayout->addWidget(sep1);

    // Snap to Grid (Shift+W)
    m_snapBtn = new QPushButton(m_contentWidget);
    m_snapBtn->setIcon(VectorIcons::get(IconType::GridDots, 14, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_snapBtn->setIconSize(QSize(14, 14));
    m_snapBtn->setToolTip("Snap to Grid (Shift+W)");
    m_snapBtn->setCheckable(true);
    m_snapBtn->setChecked(true);
    m_snapBtn->setCursor(Qt::PointingHandCursor);
    connect(m_snapBtn, &QPushButton::toggled, this, &ViewControlsBar::snapToGridToggled);
    contentLayout->addWidget(m_snapBtn);

    // Smart Guides Magnet (Shift+L)
    m_smartGuidesBtn = new QPushButton(m_contentWidget);
    m_smartGuidesBtn->setIcon(VectorIcons::get(IconType::Crosshair, 14, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_smartGuidesBtn->setIconSize(QSize(14, 14));
    m_smartGuidesBtn->setToolTip("Smart Guides (Magnet) (Shift+L)");
    m_smartGuidesBtn->setCheckable(true);
    m_smartGuidesBtn->setChecked(true);
    m_smartGuidesBtn->setCursor(Qt::PointingHandCursor);
    connect(m_smartGuidesBtn, &QPushButton::toggled, this, &ViewControlsBar::smartGuidesToggled);
    contentLayout->addWidget(m_smartGuidesBtn);

    // Spline vs Orthogonal Wire
    m_wireGroup = new QButtonGroup(m_contentWidget);
    m_wireGroup->setExclusive(true);

    m_splineWireBtn = new QPushButton(m_contentWidget);
    m_splineWireBtn->setIcon(VectorIcons::get(IconType::SplineWire, 14, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_splineWireBtn->setIconSize(QSize(14, 14));
    m_splineWireBtn->setToolTip("Spaghetti Lines (Shift+E)");
    m_splineWireBtn->setCheckable(true);
    m_splineWireBtn->setChecked(true);
    m_splineWireBtn->setCursor(Qt::PointingHandCursor);
    m_wireGroup->addButton(m_splineWireBtn);
    contentLayout->addWidget(m_splineWireBtn);

    m_orthoWireBtn = new QPushButton(m_contentWidget);
    m_orthoWireBtn->setIcon(VectorIcons::get(IconType::OrthogonalWire, 14, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_orthoWireBtn->setIconSize(QSize(14, 14));
    m_orthoWireBtn->setToolTip("Orthogonal Lines (Shift+E)");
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
    sep2->setStyleSheet("background-color: #334155; max-width: 1px; margin: 3px 1px;");
    contentLayout->addWidget(sep2);

    // Clear / Trash Button
    m_clearBtn = new QPushButton(m_contentWidget);
    m_clearBtn->setObjectName("trashBtn");
    m_clearBtn->setIcon(VectorIcons::get(IconType::Trash, 14, "#cbd5e1", "#ffffff", "#f87171"));
    m_clearBtn->setIconSize(QSize(14, 14));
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

void ViewControlsBar::setSnapToGrid(bool enabled) {
    if (m_snapBtn && m_snapBtn->isChecked() != enabled) {
        m_snapBtn->blockSignals(true);
        m_snapBtn->setChecked(enabled);
        m_snapBtn->blockSignals(false);
    }
}

void ViewControlsBar::setSmartGuides(bool enabled) {
    if (m_smartGuidesBtn && m_smartGuidesBtn->isChecked() != enabled) {
        m_smartGuidesBtn->blockSignals(true);
        m_smartGuidesBtn->setChecked(enabled);
        m_smartGuidesBtn->blockSignals(false);
    }
}

void ViewControlsBar::setOrthogonalWire(bool orthogonal) {
    if (orthogonal) {
        if (m_orthoWireBtn) m_orthoWireBtn->setChecked(true);
    } else {
        if (m_splineWireBtn) m_splineWireBtn->setChecked(true);
    }
}

} // namespace UI
