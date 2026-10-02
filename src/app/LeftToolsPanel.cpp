#include "LeftToolsPanel.h"
#include "VectorIcons.h"
#include <QFrame>
#include <QGraphicsDropShadowEffect>

namespace UI {

LeftToolsPanel::LeftToolsPanel(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void LeftToolsPanel::setupUi() {
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("LeftToolsPanel");
    setStyleSheet(
        "QWidget#LeftToolsPanel {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #151e2d, stop:0.5 #101723, stop:1 #0c121c);"
        "  border: 1px solid #263348;"
        "  border-top: 1px solid #3d506d;"
        "  border-radius: 10px;"
        "}"
        "QPushButton {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #1e2a3c, stop:1 #141c29);"
        "  border: 1px solid #28374d;"
        "  border-top: 1px solid #3d5272;"
        "  border-radius: 7px;"
        "  min-width: 32px;"
        "  max-width: 32px;"
        "  min-height: 32px;"
        "  max-height: 32px;"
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
    );

    auto* shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(28);
    shadow->setColor(QColor(0, 0, 0, 180));
    shadow->setOffset(0, 6);
    setGraphicsEffect(shadow);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 6, 5, 6);
    layout->setSpacing(5);

    // Drag handle pill at the top
    auto* handlePill = new QFrame(this);
    handlePill->setFixedSize(20, 3);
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
    btn->setIcon(VectorIcons::get(iconType, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    btn->setIconSize(QSize(16, 16));
    btn->setToolTip(QString("%1 [%2]").arg(tooltip, shortcut));
    btn->setCheckable(true);
    btn->setCursor(Qt::PointingHandCursor);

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
