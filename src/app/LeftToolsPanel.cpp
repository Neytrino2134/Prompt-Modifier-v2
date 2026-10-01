#include "LeftToolsPanel.h"
#include "VectorIcons.h"
#include <QFrame>

namespace UI {

LeftToolsPanel::LeftToolsPanel(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void LeftToolsPanel::setupUi() {
    setObjectName("LeftToolsPanel");
    setAttribute(Qt::WA_StyledBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setStyleSheet(
        "QWidget#LeftToolsPanel {"
        "  background-color: rgba(15, 23, 42, 0.92);"
        "  border: 1px solid rgba(45, 55, 75, 0.85);"
        "  border-radius: 12px;"
        "}"
        "QPushButton {"
        "  background-color: #21293a;"
        "  border: 1px solid rgba(55, 68, 92, 0.6);"
        "  border-radius: 8px;"
        "  min-width: 32px;"
        "  max-width: 32px;"
        "  min-height: 32px;"
        "  max-height: 32px;"
        "  padding: 0px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #2c374d;"
        "  border-color: rgba(75, 90, 120, 0.8);"
        "}"
        "QPushButton:checked {"
        "  background-color: #0284c7;"
        "  border: 1px solid #38bdf8;"
        "}"
    );

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 7, 6, 7);
    layout->setSpacing(5);

    // Drag handle pill at the top
    auto* handlePill = new QFrame(this);
    handlePill->setFixedSize(22, 3);
    handlePill->setStyleSheet("background-color: #334155; border-radius: 1px;");
    layout->addWidget(handlePill, 0, Qt::AlignCenter);

    m_buttonGroup = new QButtonGroup(this);
    m_buttonGroup->setExclusive(true);

    auto* editBtn = createToolButton(IconType::EditPointer, "Edit Tool (V)", "V", CanvasTool::Edit);
    auto* cutterBtn = createToolButton(IconType::CutCircle, "Cut Connection (C) / (Hold Ctrl)", "C", CanvasTool::Cutter);
    auto* selectBtn = createToolButton(IconType::SelectMarquee, "Selection Tool (S) / (Hold Shift)", "S", CanvasTool::Selection);
    auto* rerouteBtn = createToolButton(IconType::RerouteFast, "Reroute (R) / (Hold Ctrl+Alt)", "R", CanvasTool::Reroute);

    editBtn->setChecked(true);

    layout->addWidget(editBtn);
    layout->addWidget(cutterBtn);
    layout->addWidget(selectBtn);
    layout->addWidget(rerouteBtn);

    adjustSize();
}

QPushButton* LeftToolsPanel::createToolButton(IconType iconType, const QString& tooltip, const QString& shortcut, CanvasTool tool) {
    auto* btn = new QPushButton(this);
    btn->setIcon(VectorIcons::get(iconType, 18, "#cbd5e1", "#ffffff", "#f1f5f9"));
    btn->setIconSize(QSize(18, 18));
    btn->setCursor(Qt::PointingHandCursor);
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
