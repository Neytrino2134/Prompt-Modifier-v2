#include "LeftToolsPanel.h"
#include <QFrame>

namespace UI {

LeftToolsPanel::LeftToolsPanel(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void LeftToolsPanel::setupUi() {
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        "UI--LeftToolsPanel {"
        "  background-color: rgba(18, 22, 30, 0.88);"
        "  border: 1px solid rgba(55, 65, 85, 0.7);"
        "  border-radius: 10px;"
        "}"
        "QPushButton {"
        "  background-color: rgba(30, 36, 48, 0.75);"
        "  color: #cbd5e1;"
        "  border: 1px solid rgba(55, 65, 85, 0.5);"
        "  border-radius: 6px;"
        "  min-width: 34px;"
        "  max-width: 34px;"
        "  min-height: 34px;"
        "  max-height: 34px;"
        "  font-size: 14px;"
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
    );

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 7, 5, 7);
    layout->setSpacing(6);

    // Drag handle pill at the top
    auto* handlePill = new QFrame(this);
    handlePill->setFixedSize(20, 3);
    handlePill->setStyleSheet("background-color: rgba(100, 116, 139, 0.6); border-radius: 1px;");
    layout->addWidget(handlePill, 0, Qt::AlignCenter);

    m_buttonGroup = new QButtonGroup(this);
    m_buttonGroup->setExclusive(true);

    auto* editBtn = createToolButton("↖", "Edit", "V", CanvasTool::Edit);
    auto* selectBtn = createToolButton("⬚", "Selection (S) / (Hold Shift)", "S", CanvasTool::Selection);
    auto* cutterBtn = createToolButton("✂", "Cut Connection (C) / (Hold Ctrl)", "C", CanvasTool::Cutter);
    auto* rerouteBtn = createToolButton("»", "Reroute (R) / (Hold Ctrl+Alt)", "R", CanvasTool::Reroute);

    editBtn->setChecked(true);

    layout->addWidget(editBtn);
    layout->addWidget(selectBtn);
    layout->addWidget(cutterBtn);
    layout->addWidget(rerouteBtn);

    // Separator line
    auto* sep = new QFrame(this);
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet("background-color: rgba(55, 65, 85, 0.5); max-height: 1px; margin: 2px 0;");
    layout->addWidget(sep);

    // Pin button
    auto* pinBtn = new QPushButton("📌", this);
    pinBtn->setToolTip("Pin Tools Panel");
    pinBtn->setCheckable(true);
    pinBtn->setChecked(true);
    connect(pinBtn, &QPushButton::toggled, this, [this](bool checked) {
        m_isPinned = checked;
    });
    layout->addWidget(pinBtn);

    adjustSize();
}

QPushButton* LeftToolsPanel::createToolButton(const QString& iconText, const QString& tooltip, const QString& shortcut, CanvasTool tool) {
    auto* btn = new QPushButton(iconText, this);
    if (tooltip.contains("(")) {
        btn->setToolTip(tooltip);
    } else {
        btn->setToolTip(QString("%1 (%2)").arg(tooltip, shortcut));
    }
    btn->setCheckable(true);

    m_buttonGroup->addButton(btn, static_cast<int>(tool));

    connect(btn, &QPushButton::clicked, this, [this, tool]() {
        m_activeTool = tool;
        emit toolChanged(tool);
    });

    return btn;
}

void LeftToolsPanel::setActiveTool(CanvasTool tool) {
    m_activeTool = tool;
    auto* btn = m_buttonGroup->button(static_cast<int>(tool));
    if (btn && !btn->isChecked()) {
        const QSignalBlocker blocker(m_buttonGroup);
        btn->setChecked(true);
    }
}

} // namespace UI
