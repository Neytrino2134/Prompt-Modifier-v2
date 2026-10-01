#include "ViewControlsBar.h"
#include <QFrame>
#include <cmath>

namespace UI {

ViewControlsBar::ViewControlsBar(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void ViewControlsBar::setupUi() {
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        "UI--ViewControlsBar {"
        "  background-color: rgba(15, 23, 42, 0.94);"
        "  border: 1px solid rgba(45, 55, 75, 0.85);"
        "  border-radius: 10px;"
        "}"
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

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setSpacing(5);

    // 1. Collapse / Expand '<'
    m_collapseBtn = new QPushButton(this);
    m_collapseBtn->setIcon(VectorIcons::get(IconType::ChevronLeft, 14, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_collapseBtn->setIconSize(QSize(14, 14));
    m_collapseBtn->setToolTip("Collapse / Toggle Left Tools");
    m_collapseBtn->setCursor(Qt::PointingHandCursor);
    connect(m_collapseBtn, &QPushButton::clicked, this, &ViewControlsBar::collapseToggled);
    layout->addWidget(m_collapseBtn);

    // 2. Eye / Visibility
    m_previewBtn = new QPushButton(this);
    m_previewBtn->setIcon(VectorIcons::get(IconType::Eye, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_previewBtn->setIconSize(QSize(16, 16));
    m_previewBtn->setToolTip("Media Viewer / Preview Toggle");
    m_previewBtn->setCursor(Qt::PointingHandCursor);
    connect(m_previewBtn, &QPushButton::clicked, this, &ViewControlsBar::previewToggled);
    layout->addWidget(m_previewBtn);

    // 3. Search / Frame Selection or All (F)
    m_frameBtn = new QPushButton(this);
    m_frameBtn->setIcon(VectorIcons::get(IconType::Search, 15, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_frameBtn->setIconSize(QSize(15, 15));
    m_frameBtn->setToolTip("Frame Selection / All (F)");
    m_frameBtn->setCursor(Qt::PointingHandCursor);
    connect(m_frameBtn, &QPushButton::clicked, this, &ViewControlsBar::frameViewRequested);
    layout->addWidget(m_frameBtn);

    // 4. Zoom Slider
    m_zoomSlider = new QSlider(Qt::Horizontal, this);
    m_zoomSlider->setRange(10, 300);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(65);
    m_zoomSlider->setToolTip("Zoom Level");
    m_zoomSlider->setCursor(Qt::PointingHandCursor);
    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int val) {
        if (!m_isUpdatingSlider) {
            emit zoomSliderChanged(static_cast<float>(val) / 100.0f);
        }
    });
    layout->addWidget(m_zoomSlider);

    // 5. Zoom Badge Label
    m_zoomLabel = new QLabel("100%", this);
    m_zoomLabel->setObjectName("zoomBadge");
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_zoomLabel);

    auto addSep = [this, layout]() {
        auto* sep = new QFrame(this);
        sep->setFrameShape(QFrame::VLine);
        sep->setStyleSheet("background-color: rgba(45, 55, 75, 0.6); max-width: 1px; margin: 3px 1px;");
        layout->addWidget(sep);
    };

    addSep();

    // 6. Snap to Grid ':::'
    m_snapBtn = new QPushButton(this);
    m_snapBtn->setIcon(VectorIcons::get(IconType::GridDots, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_snapBtn->setIconSize(QSize(16, 16));
    m_snapBtn->setToolTip("Toggle Snap to Grid");
    m_snapBtn->setCheckable(true);
    m_snapBtn->setCursor(Qt::PointingHandCursor);
    connect(m_snapBtn, &QPushButton::toggled, this, &ViewControlsBar::snapToGridToggled);
    layout->addWidget(m_snapBtn);

    // 7. Center Crosshair '⊹'
    m_crosshairBtn = new QPushButton(this);
    m_crosshairBtn->setIcon(VectorIcons::get(IconType::Crosshair, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_crosshairBtn->setIconSize(QSize(16, 16));
    m_crosshairBtn->setToolTip("Reset Zoom 1:1 / Center View (Ctrl+0)");
    m_crosshairBtn->setCursor(Qt::PointingHandCursor);
    connect(m_crosshairBtn, &QPushButton::clicked, this, &ViewControlsBar::resetZoomRequested);
    layout->addWidget(m_crosshairBtn);

    // 8. Wire Styles Group: Spline ~ and Ortho ⌐
    m_wireGroup = new QButtonGroup(this);
    m_wireGroup->setExclusive(true);

    m_splineWireBtn = new QPushButton(this);
    m_splineWireBtn->setIcon(VectorIcons::get(IconType::SplineWire, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_splineWireBtn->setIconSize(QSize(16, 16));
    m_splineWireBtn->setToolTip("Curved Spline Connections");
    m_splineWireBtn->setCheckable(true);
    m_splineWireBtn->setCursor(Qt::PointingHandCursor);
    m_wireGroup->addButton(m_splineWireBtn, 0);
    layout->addWidget(m_splineWireBtn);

    m_orthoWireBtn = new QPushButton(this);
    m_orthoWireBtn->setIcon(VectorIcons::get(IconType::OrthogonalWire, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_orthoWireBtn->setIconSize(QSize(16, 16));
    m_orthoWireBtn->setToolTip("Stepped Orthogonal Connections");
    m_orthoWireBtn->setCheckable(true);
    m_orthoWireBtn->setChecked(true); // default active matching image 2
    m_orthoWireBtn->setCursor(Qt::PointingHandCursor);
    m_wireGroup->addButton(m_orthoWireBtn, 1);
    layout->addWidget(m_orthoWireBtn);

    connect(m_orthoWireBtn, &QPushButton::toggled, this, [this](bool checked) {
        emit wireStyleToggled(checked);
    });

    addSep();

    // 9. Trash / Clear Canvas '🗑'
    m_clearBtn = new QPushButton(this);
    m_clearBtn->setObjectName("trashBtn");
    m_clearBtn->setIcon(VectorIcons::get(IconType::Trash, 16, "#f87171", "#ef4444", "#fca5a5"));
    m_clearBtn->setIconSize(QSize(16, 16));
    m_clearBtn->setToolTip("Clear Entire Canvas");
    m_clearBtn->setCursor(Qt::PointingHandCursor);
    connect(m_clearBtn, &QPushButton::clicked, this, &ViewControlsBar::clearCanvasRequested);
    layout->addWidget(m_clearBtn);

    // 10. Save Project '💾'
    m_saveBtn = new QPushButton(this);
    m_saveBtn->setIcon(VectorIcons::get(IconType::Save, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_saveBtn->setIconSize(QSize(16, 16));
    m_saveBtn->setToolTip("Save Canvas Project (Ctrl+S)");
    m_saveBtn->setCursor(Qt::PointingHandCursor);
    connect(m_saveBtn, &QPushButton::clicked, this, &ViewControlsBar::saveProjectRequested);
    layout->addWidget(m_saveBtn);

    // 11. Load Project '📁'
    m_loadBtn = new QPushButton(this);
    m_loadBtn->setIcon(VectorIcons::get(IconType::Folder, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    m_loadBtn->setIconSize(QSize(16, 16));
    m_loadBtn->setToolTip("Open Canvas Project (Ctrl+O)");
    m_loadBtn->setCursor(Qt::PointingHandCursor);
    connect(m_loadBtn, &QPushButton::clicked, this, &ViewControlsBar::loadProjectRequested);
    layout->addWidget(m_loadBtn);

    adjustSize();
}

void ViewControlsBar::updateZoom(float zoom) {
    m_isUpdatingSlider = true;
    int intZoom = static_cast<int>(std::round(zoom * 100.0f));
    if (m_zoomSlider) m_zoomSlider->setValue(intZoom);
    if (m_zoomLabel) m_zoomLabel->setText(QString("%1%").arg(intZoom));
    m_isUpdatingSlider = false;
}

} // namespace UI
