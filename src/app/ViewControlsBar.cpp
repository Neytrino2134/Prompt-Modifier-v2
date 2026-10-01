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
        "  background-color: rgba(18, 22, 30, 0.90);"
        "  border: 1px solid rgba(55, 65, 85, 0.75);"
        "  border-radius: 10px;"
        "}"
        "QPushButton {"
        "  background-color: rgba(30, 36, 48, 0.85);"
        "  color: #cbd5e1;"
        "  border: 1px solid rgba(55, 65, 85, 0.5);"
        "  border-radius: 6px;"
        "  min-width: 28px;"
        "  max-width: 28px;"
        "  min-height: 28px;"
        "  max-height: 28px;"
        "  font-size: 12px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "  border: 1px solid #38bdf8;"
        "}"
        "QPushButton:checked {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "  border: 1px solid #38bdf8;"
        "}"
        "QLabel {"
        "  color: #94a3b8;"
        "  font-size: 11px;"
        "  font-family: 'Segoe UI', monospace;"
        "  min-width: 42px;"
        "}"
        "QSlider::groove:horizontal {"
        "  height: 4px;"
        "  background: rgba(55, 65, 85, 0.7);"
        "  border-radius: 2px;"
        "}"
        "QSlider::sub-page:horizontal {"
        "  background: #0284c7;"
        "  border-radius: 2px;"
        "}"
        "QSlider::handle:horizontal {"
        "  background: #38bdf8;"
        "  border: 1px solid #0284c7;"
        "  width: 12px;"
        "  margin-top: -4px;"
        "  margin-bottom: -4px;"
        "  border-radius: 6px;"
        "}"
    );

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 5, 8, 5);
    layout->setSpacing(6);

    // Zoom Controls
    m_zoomOutBtn = new QPushButton("－", this);
    m_zoomOutBtn->setToolTip("Zoom Out (Ctrl+Minus)");
    connect(m_zoomOutBtn, &QPushButton::clicked, this, &ViewControlsBar::zoomOutRequested);
    layout->addWidget(m_zoomOutBtn);

    m_zoomSlider = new QSlider(Qt::Horizontal, this);
    m_zoomSlider->setRange(10, 300);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(70);
    m_zoomSlider->setToolTip("Zoom Level");
    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int val) {
        if (!m_isUpdatingSlider) {
            emit zoomSliderChanged(static_cast<float>(val) / 100.0f);
        }
    });
    layout->addWidget(m_zoomSlider);

    m_zoomInBtn = new QPushButton("＋", this);
    m_zoomInBtn->setToolTip("Zoom In (Ctrl+Plus)");
    connect(m_zoomInBtn, &QPushButton::clicked, this, &ViewControlsBar::zoomInRequested);
    layout->addWidget(m_zoomInBtn);

    m_zoomLabel = new QLabel("100%", this);
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_zoomLabel);

    m_resetZoomBtn = new QPushButton("1:1", this);
    m_resetZoomBtn->setToolTip("Reset Zoom to 100% (Ctrl+0)");
    connect(m_resetZoomBtn, &QPushButton::clicked, this, &ViewControlsBar::resetZoomRequested);
    layout->addWidget(m_resetZoomBtn);

    m_frameBtn = new QPushButton("⛶", this);
    m_frameBtn->setToolTip("Frame Selection / All (F)");
    connect(m_frameBtn, &QPushButton::clicked, this, &ViewControlsBar::frameViewRequested);
    layout->addWidget(m_frameBtn);

    auto* sep1 = new QFrame(this);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setStyleSheet("background-color: rgba(55, 65, 85, 0.4); max-width: 1px; margin: 2px 0;");
    layout->addWidget(sep1);

    m_snapBtn = new QPushButton("🧲", this);
    m_snapBtn->setToolTip("Toggle Snap to Grid");
    m_snapBtn->setCheckable(true);
    connect(m_snapBtn, &QPushButton::toggled, this, &ViewControlsBar::snapToGridToggled);
    layout->addWidget(m_snapBtn);

    m_wireStyleBtn = new QPushButton("〰", this);
    m_wireStyleBtn->setToolTip("Toggle Wire Style (Curved Spline / Stepped Orthogonal)");
    m_wireStyleBtn->setCheckable(true);
    connect(m_wireStyleBtn, &QPushButton::toggled, this, &ViewControlsBar::wireStyleToggled);
    layout->addWidget(m_wireStyleBtn);

    auto* sep2 = new QFrame(this);
    sep2->setFrameShape(QFrame::VLine);
    sep2->setStyleSheet("background-color: rgba(55, 65, 85, 0.4); max-width: 1px; margin: 2px 0;");
    layout->addWidget(sep2);

    m_saveBtn = new QPushButton("💾", this);
    m_saveBtn->setToolTip("Save Canvas Project (Ctrl+S)");
    connect(m_saveBtn, &QPushButton::clicked, this, &ViewControlsBar::saveProjectRequested);
    layout->addWidget(m_saveBtn);

    m_loadBtn = new QPushButton("📂", this);
    m_loadBtn->setToolTip("Open Canvas Project (Ctrl+O)");
    connect(m_loadBtn, &QPushButton::clicked, this, &ViewControlsBar::loadProjectRequested);
    layout->addWidget(m_loadBtn);

    m_clearBtn = new QPushButton("🗑", this);
    m_clearBtn->setToolTip("Clear Canvas");
    connect(m_clearBtn, &QPushButton::clicked, this, &ViewControlsBar::clearCanvasRequested);
    layout->addWidget(m_clearBtn);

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
