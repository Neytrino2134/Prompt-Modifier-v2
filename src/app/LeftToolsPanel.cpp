#include "LeftToolsPanel.h"
#include "VectorIcons.h"
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <algorithm>

namespace UI {

LeftToolsPanel::LeftToolsPanel(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void LeftToolsPanel::setupUi() {
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("LeftToolsPanel");
    setMouseTracking(true);
    setStyleSheet(
        "QWidget#LeftToolsPanel {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #151e2d, stop:0.5 #101723, stop:1 #0c121c);"
        "  border: 1px solid #263348;"
        "  border-top: 1px solid #3d506d;"
        "  border-radius: 10px;"
        "}"
        "QFrame#handlePill {"
        "  background-color: #475569;"
        "  border-radius: 2px;"
        "}"
        "QFrame#handlePill:hover {"
        "  background-color: #00d2ff;"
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
        "  background: #0096c7;"
        "  border: 1px solid #38bdf8;"
        "  border-top: 1px solid #7dd3fc;"
        "}"
        "QPushButton:checked {"
        "  background: #0096c7;"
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
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    // Drag handle pill at the top (acts like a rail handle)
    m_handlePill = new QFrame(this);
    m_handlePill->setObjectName("handlePill");
    m_handlePill->setFixedSize(18, 3);
    m_handlePill->setToolTip("Drag up/down to reposition panel");
    m_handlePill->setCursor(Qt::SizeVerCursor);
    layout->addWidget(m_handlePill, 0, Qt::AlignCenter);

    m_buttonGroup = new QButtonGroup(this);
    m_buttonGroup->setExclusive(true);

    auto* editBtn = createToolButton(IconType::EditPointer, "Edit Tool", "V", CanvasTool::Edit);
    auto* cutterBtn = createToolButton(IconType::CutCircle, "Cut Connection\nHold Ctrl to slice wires", "C", CanvasTool::Cutter);
    auto* selectBtn = createToolButton(IconType::SelectMarquee, "Selection Tool\nHold Shift for additive select", "S", CanvasTool::Selection);
    auto* rerouteBtn = createToolButton(IconType::RerouteFast, "Reroute Tool\nHold Ctrl+Alt to spawn dot", "R", CanvasTool::Reroute);

    editBtn->setChecked(true);

    layout->addWidget(editBtn);
    layout->addWidget(cutterBtn);
    layout->addWidget(selectBtn);
    layout->addWidget(rerouteBtn);

    adjustSize();
}

QPushButton* LeftToolsPanel::createToolButton(IconType iconType, const QString& tooltip, const QString& shortcut, CanvasTool tool) {
    auto* btn = new QPushButton(this);
    btn->setIcon(VectorIcons::get(iconType, 14, "#cbd5e1", "#ffffff", "#f1f5f9"));
    btn->setIconSize(QSize(14, 14));
    btn->setToolTip(shortcut.isEmpty() ? tooltip : QString("%1 [%2]").arg(tooltip, shortcut));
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

void LeftToolsPanel::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && event->pos().y() <= 20) {
        m_isDragging = true;
        m_dragStartGlobalY = static_cast<int>(event->globalPosition().y());
        m_dragStartPanelY = pos().y();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void LeftToolsPanel::mouseMoveEvent(QMouseEvent* event) {
    if (m_isDragging) {
        int deltaY = static_cast<int>(event->globalPosition().y()) - m_dragStartGlobalY;
        int targetY = m_dragStartPanelY + deltaY;

        int minY = 16;
        int parentH = parentWidget() ? parentWidget()->height() : 800;
        int maxY = parentH - height() - 16;
        if (m_bottomLimitY > 0) {
            maxY = std::min(maxY, m_bottomLimitY - height() - 12);
        }
        targetY = std::clamp(targetY, minY, std::max(minY, maxY));
        m_savedY = targetY;
        move(pos().x(), targetY);
        event->accept();
        return;
    }

    if (event->pos().y() <= 20) {
        setCursor(Qt::SizeVerCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }

    QWidget::mouseMoveEvent(event);
}

void LeftToolsPanel::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isDragging) {
        m_isDragging = false;
        setCursor(event->pos().y() <= 20 ? Qt::SizeVerCursor : Qt::ArrowCursor);
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void LeftToolsPanel::setBottomLimit(int bottomLimitY) {
    m_bottomLimitY = bottomLimitY;
}

void LeftToolsPanel::clampPosition(int parentHeight, int bottomLimitY) {
    m_bottomLimitY = bottomLimitY;
    int minY = 16;
    int maxY = parentHeight - height() - 16;
    if (bottomLimitY > 0) {
        maxY = std::min(maxY, bottomLimitY - height() - 12);
    }
    int targetY = std::clamp(m_savedY, minY, std::max(minY, maxY));
    m_savedY = targetY;
    move(16, targetY);
}

} // namespace UI
