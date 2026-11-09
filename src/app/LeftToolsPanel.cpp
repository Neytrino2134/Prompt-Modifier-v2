#include "UiDesign.h"
#include "LeftToolsPanel.h"
#include "VectorIcons.h"
#include <QFrame>
#include <algorithm>

namespace UI {

LeftToolsPanel::LeftToolsPanel(QWidget* parent)
    : ToolPanelSurface(parent,10) {
    setupUi();
}

void LeftToolsPanel::setupUi() {
    setAttribute(Qt::WA_StyledBackground, false);
    setObjectName("LeftToolsPanel");
    setProperty("tooltipPlacement", "Right");
    setMouseTracking(true);
    setStyleSheet(
        "QWidget#LeftToolsPanel {"
        "  background: transparent;"
        "  border: none;"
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
        "}"
        "QPushButton:checked {"
        "  background: #007dbd;"
        "  border: 1px solid transparent;"
        "}"
    );


    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(2);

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

    auto* arrowBtn = createToolButton(IconType::MindArrow, "Arrow Tool\nDrag between objects; hold Ctrl to cut arrows\nRight-click an arrow or the canvas for line style", "", CanvasTool::Arrow);
    auto* textBtn = createToolButton(IconType::LetterT, "Text Tool\nClick or drag the canvas to place a text frame; double-click a frame to edit it; drag it to move or resize", "", CanvasTool::Text);

    auto* rectBtn = createToolButton(IconType::RectangleMark, "Rectangle Tool\nDrag to mark an area; drawn over an image or text frame it sticks to it", "", CanvasTool::Rectangle);

    editBtn->setChecked(true);

    layout->addWidget(editBtn);
    layout->addWidget(cutterBtn);
    layout->addWidget(selectBtn);
    layout->addWidget(rerouteBtn);
    layout->addWidget(arrowBtn);
    layout->addWidget(textBtn);
    layout->addWidget(rectBtn);

    // Modern style only: keeps the panel open while auto-hide is on.
    m_pinBtn = new QPushButton(this);
    // Pinned state tints only the icon (theme accent), never the button background.
    m_pinBtn->setCursor(Qt::PointingHandCursor);
    m_pinBtn->setIconSize(QSize(14, 14));
    m_refreshPin = [this] {
        const bool on = pinned();
        m_pinBtn->setIcon(VectorIcons::get(IconType::PushPin, 18, on ? "#38bdf8" : "#cbd5e1", "#ffffff", on ? "#38bdf8" : "#f1f5f9"));
        m_pinBtn->setToolTip(on ? "Unpin Panel\nLet the panel hide again" : "Pin Panel\nKeep the panel open while auto-hide is on");
    };
    m_refreshPin();
    connect(m_pinBtn, &QPushButton::clicked, this, [this] {
        setPinned(!pinned());
        m_refreshPin();
    });
    m_pinBtn->setVisible(false);
    layout->addWidget(m_pinBtn);
    setAutoHideHold([this] { return m_isDragging; });

    setStyleSheet(Design::buttons()+"#LeftToolsPanel {background:transparent;border:0;} QPushButton {min-width:26px;max-width:26px;min-height:26px;max-height:26px;border-radius:6px;padding:0;} #handlePill {background:#53677d;border:0;border-radius:2px;min-height:3px;max-height:3px;}");
    ensurePolished();
    // QSS min-width describes the content box, adding the border to the hit area.
    // 26 px content plus the 1 px border keeps the outer geometry at 28 px,
    // including when the glass/flat switch repolishes the stylesheet.
    for(auto* button:findChildren<QPushButton*>()) {
        button->ensurePolished();
        button->setFixedSize(28,28);
    }
    layout->activate();
    adjustSize();
}

QPushButton* LeftToolsPanel::createToolButton(IconType iconType, const QString& tooltip, const QString& shortcut, CanvasTool tool) {
    auto* btn = new QPushButton(this);
    btn->setFixedSize(28, 28);
    btn->setIcon(VectorIcons::get(iconType, 18, "#cbd5e1", "#ffffff", "#f1f5f9"));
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

        int minY = m_topLimitY;
        int parentH = parentWidget() ? parentWidget()->height() : 800;
        int maxY = parentH - height() - 16;
        if (m_bottomLimitY > 0) {
            maxY = std::min(maxY, m_bottomLimitY - height() - 12);
        }
        targetY = std::clamp(targetY, minY, std::max(minY, maxY));
        m_savedY = targetY;
        placeHome(QPoint(home().x(), targetY));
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
    int minY = m_topLimitY;
    int maxY = parentHeight - height() - 16;
    if (bottomLimitY > 0) {
        maxY = std::min(maxY, bottomLimitY - height() - 12);
    }
    int targetY = std::clamp(m_savedY, minY, std::max(minY, maxY));
    m_savedY = targetY; // the main window places the panel (placeHome) with this y
}

void LeftToolsPanel::applyToolbarStyle(bool flushLeft) {
    const bool modern = ToolbarStyle::modern;
    setAttachedEdges(modern && flushLeft ? Qt::LeftEdge : Qt::Edges());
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

} // namespace UI
