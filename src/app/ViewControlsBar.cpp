#include "UiDesign.h"
#include "ViewControlsBar.h"
#include <QFrame>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <cmath>

namespace UI {

ViewControlsBar::ViewControlsBar(QWidget* parent)
    : ToolPanelSurface(parent,10) {
    setupUi();
    setStyleSheet(styleSheet()+Design::buttons()+"QPushButton {min-width:28px;max-width:28px;min-height:28px;max-height:28px;padding:0;border-radius:7px;} #ViewControlsBar {background:transparent;border:0;}");
}

void ViewControlsBar::setupUi() {
    setAttribute(Qt::WA_StyledBackground, false);
    setObjectName("ViewControlsBar");
    setStyleSheet(
        "QWidget#ViewControlsBar {"
        "  background: transparent;"
        "  border: none;"
        "  border-radius: 10px;"
        "}"
        "QPushButton {"
        "  background: #142438;"
        "  border: 1px solid transparent;"
        "  border-radius: 6px;"
        "  min-width: 28px;"
        "  max-width: 28px;"
        "  min-height: 28px;"
        "  max-height: 28px;"
        "  padding: 0px;"
        "}"
        "QPushButton:hover {"
        "  background: #007dbd;"
        "  border: 1px solid transparent;"
        "  color: #ffffff;"
        "}"
        "QPushButton:checked {"
        "  background: #007dbd;"
        "  border: 1px solid transparent;"
        "  color: #ffffff;"
        "}"
        "QPushButton#trashBtn:hover {"
        "  background-color: #dc2626;"
        "  border: 1px solid transparent;"
        "  color: #ffffff;"
        "}"
        "QPushButton#zoomBadge {"
        "  background: #142438;"
        "  color: #f1f5f9;"
        "  border: 1px solid transparent;"
        "  border-radius: 6px;"
        "  font-size: 11px;"
        "  font-weight: 700;"
        "  padding: 0px;"
        "}"
        "QPushButton#zoomBadge:hover {"
        "  background: #007dbd;"
        "  border: 1px solid transparent;"
        "  color: #ffffff;"
        "}"
        "QPushButton#zoomBadge:pressed {"
        "  background: #007dbd;"
        "  border: 1px solid transparent;"
        "  color: #ffffff;"
        "}"
        "QSlider::groove:horizontal {"
        "  height: 4px;"
        "  background: rgba(255, 255, 255, 0.12);"
        "  border-radius: 2px;"
        "}"
        "QSlider::sub-page:horizontal {"
        "  background: #007dbd;"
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
        "QSlider::groove:vertical {"
        "  width: 4px;"
        "  background: rgba(255, 255, 255, 0.12);"
        "  border-radius: 2px;"
        "}"
        "QSlider::sub-page:vertical {"
        "  background: #007dbd;"
        "  border-radius: 2px;"
        "}"
        "QSlider::handle:vertical {"
        "  background: #0ea5e9;"
        "  border: 1.5px solid #38bdf8;"
        "  width: 14px;"
        "  height: 14px;"
        "  margin-left: -5px;"
        "  margin-right: -5px;"
        "  border-radius: 7px;"
        "}"
    );


    // 1. Collapse / Expand '<'
    m_collapseBtn = new QPushButton(this);
    m_collapseBtn->setIconSize(QSize(14, 14));
    m_collapseBtn->setToolTip("Collapse View Controls");
    m_collapseBtn->setCursor(Qt::PointingHandCursor);
    connect(m_collapseBtn, &QPushButton::clicked, this, [this]() {
        if (m_contentWidget) {
            const QVariant shown = property("contentShown");
            setContentExpanded(!(shown.isValid() ? shown.toBool() : m_contentWidget->isVisible()));
        }
    });

    // Modern style only: keeps the panel open while auto-hide is on.
    m_pinBtn = new QPushButton(this);
    // Pinned state tints only the icon (theme accent), never the button background.
    m_pinBtn->setFixedSize(28, 28);
    m_pinBtn->setCursor(Qt::PointingHandCursor);
    m_pinBtn->setIconSize(QSize(14, 14));
    m_refreshPin = [this] {
        const bool on = pinned();
        m_pinBtn->setIcon(VectorIcons::get(IconType::PushPin, 15, on ? "#38bdf8" : "#cbd5e1", "#ffffff", on ? "#38bdf8" : "#f1f5f9"));
        m_pinBtn->setToolTip(on ? "Unpin Panel\nLet the panel hide again" : "Pin Panel\nKeep the panel open while auto-hide is on");
    };
    m_refreshPin();
    connect(m_pinBtn, &QPushButton::clicked, this, [this] {
        setPinned(!pinned());
        m_refreshPin();
    });
    m_pinBtn->setVisible(false);

    // 2. Content Widget containing the controls
    m_contentWidget = new QWidget(this);
    m_contentWidget->setObjectName("contentWidget");

    // Reset Camera Position (Eye button)
    m_resetCameraBtn = new QPushButton(m_contentWidget);
    m_resetCameraBtn->setIcon(VectorIcons::get(IconType::Eye, 15, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_resetCameraBtn->setIconSize(QSize(14, 14));
    m_resetCameraBtn->setToolTip("Reset Camera Position (100%)");
    m_resetCameraBtn->setCursor(Qt::PointingHandCursor);
    connect(m_resetCameraBtn, &QPushButton::clicked, this, &ViewControlsBar::resetCameraRequested);

    // Dolly Zoom Tool Button (Magnifying Glass)
    m_dollyZoomBtn = new QPushButton(m_contentWidget);
    m_dollyZoomBtn->setIcon(VectorIcons::get(IconType::Search, 14, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_dollyZoomBtn->setIconSize(QSize(14, 14));
    m_dollyZoomBtn->setToolTip("Dolly Zoom Tool (Drag Left/Right on Canvas to Zoom) [Z]");
    m_dollyZoomBtn->setCheckable(true);
    m_dollyZoomBtn->setCursor(Qt::PointingHandCursor);
    connect(m_dollyZoomBtn, &QPushButton::toggled, this, &ViewControlsBar::dollyZoomToggled);

    // Zoom Step Out (-)
    m_zoomOutBtn = new QPushButton(m_contentWidget);
    m_zoomOutBtn->setIcon(VectorIcons::get(IconType::Minus, 13, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_zoomOutBtn->setIconSize(QSize(13, 13));
    m_zoomOutBtn->setToolTip("Zoom Out (-15%) (Ctrl -)");
    m_zoomOutBtn->setCursor(Qt::PointingHandCursor);
    connect(m_zoomOutBtn, &QPushButton::clicked, this, &ViewControlsBar::zoomOutRequested);

    // Zoom Slider
    m_zoomSlider = new QSlider(m_contentWidget);
    m_zoomSlider->setRange(10, 300); // 10% to 300%
    m_zoomSlider->setValue(100);
    m_zoomSlider->setToolTip("Zoom Level (10% - 300%)");
    m_zoomSlider->setCursor(Qt::PointingHandCursor);
    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_isUpdatingSlider) return;
        float zoom = static_cast<float>(val) / 100.0f;
        m_zoomBadgeBtn->setText(QString("%1%").arg(val));
        emit zoomSliderChanged(zoom);
    });

    // Zoom Step In (+)
    m_zoomInBtn = new QPushButton(m_contentWidget);
    m_zoomInBtn->setIcon(VectorIcons::get(IconType::Plus, 13, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_zoomInBtn->setIconSize(QSize(13, 13));
    m_zoomInBtn->setToolTip("Zoom In (+15%) (Ctrl +)");
    m_zoomInBtn->setCursor(Qt::PointingHandCursor);
    connect(m_zoomInBtn, &QPushButton::clicked, this, &ViewControlsBar::zoomInRequested);

    // Zoom Percentage Badge Button (Click to reset to 100%)
    m_zoomBadgeBtn = new QPushButton("100%", m_contentWidget);
    m_zoomBadgeBtn->setObjectName("zoomBadge");
    m_zoomBadgeBtn->setCursor(Qt::PointingHandCursor);
    m_zoomBadgeBtn->setToolTip("Click to Reset Zoom to 100% (Ctrl 0)");
    connect(m_zoomBadgeBtn, &QPushButton::clicked, this, &ViewControlsBar::resetZoomRequested);

    // Separator 1 (Dark subtle line)
    m_sep1 = new QFrame(m_contentWidget);
    m_sep1->setFrameShape(QFrame::NoFrame);

    // Snap to Grid (Shift+W)
    m_snapBtn = new QPushButton(m_contentWidget);
    m_snapBtn->setIcon(VectorIcons::get(IconType::GridDots, 14, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_snapBtn->setIconSize(QSize(14, 14));
    m_snapBtn->setToolTip("Snap to Grid (Shift+W)");
    m_snapBtn->setCheckable(true);
    m_snapBtn->setChecked(false);
    m_snapBtn->setCursor(Qt::PointingHandCursor);
    connect(m_snapBtn, &QPushButton::toggled, this, &ViewControlsBar::snapToGridToggled);

    // Smart Guides Magnet (Shift+L)
    m_smartGuidesBtn = new QPushButton(m_contentWidget);
    m_smartGuidesBtn->setIcon(VectorIcons::get(IconType::Crosshair, 14, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_smartGuidesBtn->setIconSize(QSize(14, 14));
    m_smartGuidesBtn->setToolTip("Smart Guides (Magnet) (Shift+L)");
    m_smartGuidesBtn->setCheckable(true);
    m_smartGuidesBtn->setChecked(false);
    m_smartGuidesBtn->setCursor(Qt::PointingHandCursor);
    connect(m_smartGuidesBtn, &QPushButton::toggled, this, &ViewControlsBar::smartGuidesToggled);

    // Spline vs Orthogonal Wire
    m_wireGroup = new QButtonGroup(m_contentWidget);
    m_wireGroup->setExclusive(true);

    m_splineWireBtn = new QPushButton(m_contentWidget);
    m_splineWireBtn->setIcon(VectorIcons::get(IconType::SplineWire, 14, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_splineWireBtn->setIconSize(QSize(14, 14));
    m_splineWireBtn->setToolTip("Spaghetti Lines (Shift+E)");
    m_splineWireBtn->setCheckable(true);
    m_splineWireBtn->setChecked(false);
    m_splineWireBtn->setCursor(Qt::PointingHandCursor);
    m_wireGroup->addButton(m_splineWireBtn);

    m_orthoWireBtn = new QPushButton(m_contentWidget);
    m_orthoWireBtn->setIcon(VectorIcons::get(IconType::OrthogonalWire, 14, "#cbd5e1", "#ffffff", "#38bdf8"));
    m_orthoWireBtn->setIconSize(QSize(14, 14));
    m_orthoWireBtn->setToolTip("Orthogonal Lines (Shift+E)");
    m_orthoWireBtn->setCheckable(true);
    m_orthoWireBtn->setChecked(true);
    m_orthoWireBtn->setCursor(Qt::PointingHandCursor);
    m_wireGroup->addButton(m_orthoWireBtn);

    connect(m_splineWireBtn, &QPushButton::clicked, this, [this]() {
        emit wireStyleChanged(0);
    });
    connect(m_orthoWireBtn, &QPushButton::clicked, this, [this]() {
        emit wireStyleChanged(1);
    });

    m_straightWireBtn=new QPushButton(m_contentWidget);
    m_straightWireBtn->setIcon(VectorIcons::get(IconType::StraightWire,14,"#cbd5e1","#ffffff","#38bdf8"));
    m_straightWireBtn->setIconSize(QSize(14,14));
    m_straightWireBtn->setToolTip("Straight Lines (Shift+E)");
    m_straightWireBtn->setCheckable(true);
    m_straightWireBtn->setCursor(Qt::PointingHandCursor);
    m_wireGroup->addButton(m_straightWireBtn);
    connect(m_straightWireBtn,&QPushButton::clicked,this,[this]{emit wireStyleChanged(2);});

    // Separator 2 (Dark subtle line)
    m_sep2 = new QFrame(m_contentWidget);
    m_sep2->setFrameShape(QFrame::NoFrame);

    // Clear / Trash Button
    m_clearBtn = new QPushButton(m_contentWidget);
    m_clearBtn->setObjectName("trashBtn");
    m_clearBtn->setIcon(VectorIcons::get(IconType::Trash, 14, "#cbd5e1", "#ffffff", "#f87171"));
    m_clearBtn->setIconSize(QSize(14, 14));
    m_clearBtn->setToolTip("Clear Canvas");
    m_clearBtn->setCursor(Qt::PointingHandCursor);
    connect(m_clearBtn, &QPushButton::clicked, this, &ViewControlsBar::clearCanvasRequested);

    // Initial build of layout (default Vertical)
    rebuildLayout();
}

void ViewControlsBar::setOrientation(Qt::Orientation orientation) {
    if (m_orientation == orientation) return;
    m_orientation = orientation;
    rebuildLayout();
}

// Slides the controls in or out by animating the content size; the host re-places the bar
// on every frame (it is anchored to the bottom of the canvas).
void ViewControlsBar::setContentExpanded(bool show) {
    if (!m_contentWidget) return;
    if (!m_slideAnim) {
        m_slideAnim = new QVariantAnimation(this);
        m_slideAnim->setDuration(200);
        m_slideAnim->setEasingCurve(QEasingCurve::InOutCubic);
        connect(m_slideAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
            if (m_orientation == Qt::Vertical) m_contentWidget->setMaximumHeight(value.toInt());
            else m_contentWidget->setMaximumWidth(value.toInt());
            adjustSize();
            emit controlsBarToggled();
        });
        connect(m_slideAnim, &QVariantAnimation::finished, this, [this]() {
            const bool shown = property("contentShown").toBool();
            m_contentWidget->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
            if (m_contentLayout) m_contentLayout->setSizeConstraint(QLayout::SetDefaultConstraint);
            if (!shown) m_contentWidget->setVisible(false);
            updateCollapseIcon();
            adjustSize();
            emit controlsBarToggled();
        });
    }
    m_slideAnim->stop();
    const bool vertical = m_orientation == Qt::Vertical;
    if (m_contentLayout) m_contentLayout->setSizeConstraint(QLayout::SetNoConstraint);
    const int full = vertical ? m_contentWidget->sizeHint().height() : m_contentWidget->sizeHint().width();
    const int current = m_contentWidget->isVisible() ? (vertical ? m_contentWidget->height() : m_contentWidget->width()) : 0;
    if (!m_contentWidget->isVisible()) {
        if (vertical) m_contentWidget->setMaximumHeight(0); else m_contentWidget->setMaximumWidth(0);
        m_contentWidget->setVisible(true);
    }
    setProperty("contentShown", show);
    updateCollapseIcon();
    m_slideAnim->setStartValue(current);
    m_slideAnim->setEndValue(show ? full : 0);
    m_slideAnim->start();
}

void ViewControlsBar::updateCollapseIcon() {
    const QVariant shown = property("contentShown");
    bool isVis = shown.isValid() ? shown.toBool() : (m_contentWidget ? m_contentWidget->isVisible() : true);
    if (m_orientation == Qt::Vertical) {
        m_collapseBtn->setIcon(VectorIcons::get(isVis ? IconType::ChevronDown : IconType::ChevronUp, 14, "#cbd5e1", "#ffffff", "#f1f5f9"));
        m_collapseBtn->setToolTip(isVis ? "Collapse View Controls" : "Expand View Controls");
    } else {
        m_collapseBtn->setIcon(VectorIcons::get(isVis ? IconType::ChevronLeft : IconType::ChevronRight, 14, "#cbd5e1", "#ffffff", "#f1f5f9"));
        m_collapseBtn->setToolTip(isVis ? "Collapse View Controls" : "Expand View Controls");
    }
}

void ViewControlsBar::rebuildLayout() {
    setProperty("tooltipPlacement", m_orientation == Qt::Vertical ? "Right" : "Top");
    // Delete existing layouts if present
    if (layout()) {
        delete layout();
    }
    if (m_contentWidget->layout()) {
        delete m_contentWidget->layout();
    }

    if (m_orientation == Qt::Vertical) {
        m_zoomSlider->hide();

        auto* rootLayout = new QVBoxLayout(this);
        rootLayout->setContentsMargins(4, 4, 4, 4);
        rootLayout->setSpacing(2);
        m_rootLayout = rootLayout;

        auto* contentLayout = new QVBoxLayout(m_contentWidget);
        contentLayout->setContentsMargins(0, 0, 0, 0);
        contentLayout->setSpacing(2);
        m_contentLayout = contentLayout;

        m_zoomBadgeBtn->setFixedSize(28, 28);
        m_zoomBadgeBtn->setStyleSheet(
            "QPushButton#zoomBadge {"
            "  background: #142438;"
            "  color: #f1f5f9;"
            "  border: 1px solid transparent;"
            "  border-radius: 6px;"
            "  font-size: 9px;"
            "  font-weight: 700;"
            "  min-width: 28px; max-width: 28px; min-height: 28px; max-height: 28px;"
            "  padding: 0px;"
            "}"
            "QPushButton#zoomBadge:hover { background: #007dbd; border: 1px solid transparent; color: #ffffff; }"
            "QPushButton#zoomBadge:pressed { background: #007dbd; border: 1px solid transparent; color: #ffffff; }"
        );

        // Dark horizontal dividers
        m_sep1->setStyleSheet("background-color: #1a2434; min-height: 1px; max-height: 1px; margin: 2px 3px; border: none;");
        m_sep2->setStyleSheet("background-color: #1a2434; min-height: 1px; max-height: 1px; margin: 2px 3px; border: none;");

        // Add items to vertical content layout
        contentLayout->addWidget(m_resetCameraBtn);
        contentLayout->addWidget(m_dollyZoomBtn);
        contentLayout->addWidget(m_zoomInBtn);
        contentLayout->addWidget(m_zoomOutBtn);
        contentLayout->addWidget(m_zoomBadgeBtn);
        contentLayout->addWidget(m_sep1);
        contentLayout->addWidget(m_snapBtn);
        contentLayout->addWidget(m_smartGuidesBtn);
        contentLayout->addWidget(m_splineWireBtn);
        contentLayout->addWidget(m_orthoWireBtn);
        contentLayout->addWidget(m_straightWireBtn);
        contentLayout->addWidget(m_sep2);
        contentLayout->addWidget(m_clearBtn);

        rootLayout->addWidget(m_contentWidget);
        rootLayout->addWidget(m_pinBtn);
        rootLayout->addWidget(m_collapseBtn);
    } else {
        m_zoomSlider->show();

        auto* rootLayout = new QHBoxLayout(this);
        rootLayout->setContentsMargins(4, 4, 4, 4);
        rootLayout->setSpacing(2);
        m_rootLayout = rootLayout;

        auto* contentLayout = new QHBoxLayout(m_contentWidget);
        contentLayout->setContentsMargins(0, 0, 0, 0);
        contentLayout->setSpacing(2);
        m_contentLayout = contentLayout;

        m_zoomSlider->setOrientation(Qt::Horizontal);
        m_zoomSlider->setFixedSize(60, 28);

        m_zoomBadgeBtn->setFixedSize(42, 28);
        m_zoomBadgeBtn->setStyleSheet(
            "QPushButton#zoomBadge {"
            "  background: #142438;"
            "  color: #f1f5f9;"
            "  border: 1px solid transparent;"
            "  border-radius: 6px;"
            "  font-size: 11px;"
            "  font-weight: 700;"
            "  min-width: 42px; max-width: 42px; min-height: 28px; max-height: 28px;"
            "  padding: 0px;"
            "}"
            "QPushButton#zoomBadge:hover { background: #007dbd; border: 1px solid transparent; color: #ffffff; }"
            "QPushButton#zoomBadge:pressed { background: #007dbd; border: 1px solid transparent; color: #ffffff; }"
        );

        // Dark vertical dividers
        m_sep1->setStyleSheet("background-color: #1a2434; min-width: 1px; max-width: 1px; margin: 3px 2px; border: none;");
        m_sep2->setStyleSheet("background-color: #1a2434; min-width: 1px; max-width: 1px; margin: 3px 2px; border: none;");

        rootLayout->addWidget(m_collapseBtn);
        rootLayout->addWidget(m_pinBtn);

        // Add items to horizontal content layout
        contentLayout->addWidget(m_resetCameraBtn);
        contentLayout->addWidget(m_dollyZoomBtn);
        contentLayout->addWidget(m_zoomOutBtn);
        contentLayout->addWidget(m_zoomSlider);
        contentLayout->addWidget(m_zoomInBtn);
        contentLayout->addWidget(m_zoomBadgeBtn);
        contentLayout->addWidget(m_sep1);
        contentLayout->addWidget(m_snapBtn);
        contentLayout->addWidget(m_smartGuidesBtn);
        contentLayout->addWidget(m_splineWireBtn);
        contentLayout->addWidget(m_orthoWireBtn);
        contentLayout->addWidget(m_straightWireBtn);
        contentLayout->addWidget(m_sep2);
        contentLayout->addWidget(m_clearBtn);

        rootLayout->addWidget(m_contentWidget);
    }

    updateCollapseIcon();
    adjustSize();
    resetEdgeBase(); // the rebuilt layout starts without the docked-edge extension
}

void ViewControlsBar::applyToolbarStyle(bool flushLeft, bool flushBottom) {
    const bool modern = ToolbarStyle::modern;
    Qt::Edges edges;
    if (modern && flushLeft) edges |= Qt::LeftEdge;
    if (modern && flushBottom) edges |= Qt::BottomEdge;
    setAttachedEdges(edges);
    setTongueAtBottom(true);
    m_pinBtn->setVisible(modern);
    if (!modern) {
        setPinned(false);
        m_refreshPin();
        stopAutoHide();
    } else {
        startAutoHide(Qt::LeftEdge, 0);
    }
    layout()->activate();
    adjustSize();
}

void ViewControlsBar::updateZoom(float zoom) {
    m_isUpdatingSlider = true;
    int val = static_cast<int>(std::round(zoom * 100.0f));
    m_zoomSlider->setValue(std::clamp(val, 10, 300));
    m_zoomBadgeBtn->setText(QString("%1%").arg(val));
    m_isUpdatingSlider = false;
}

void ViewControlsBar::setSnapToGrid(bool enabled) {
    if (m_snapBtn && m_snapBtn->isChecked() != enabled) {
        const QSignalBlocker blocker(m_snapBtn);
        m_snapBtn->setChecked(enabled);
    }
}

void ViewControlsBar::setSmartGuides(bool enabled) {
    if (m_smartGuidesBtn && m_smartGuidesBtn->isChecked() != enabled) {
        const QSignalBlocker blocker(m_smartGuidesBtn);
        m_smartGuidesBtn->setChecked(enabled);
    }
}

void ViewControlsBar::setWireStyle(int style) {
    if(style==2)m_straightWireBtn->setChecked(true);
    else setOrthogonalWire(style==1);
}

void ViewControlsBar::setOrthogonalWire(bool orthogonal) {
    if (orthogonal) {
        if (m_orthoWireBtn) m_orthoWireBtn->setChecked(true);
    } else {
        if (m_splineWireBtn) m_splineWireBtn->setChecked(true);
    }
}

void ViewControlsBar::setDollyZoomActive(bool active) {
    if (m_dollyZoomBtn && m_dollyZoomBtn->isChecked() != active) {
        const QSignalBlocker blocker(m_dollyZoomBtn);
        m_dollyZoomBtn->setChecked(active);
    }
}

bool ViewControlsBar::isDollyZoomActive() const {
    return m_dollyZoomBtn && m_dollyZoomBtn->isChecked();
}

} // namespace UI
