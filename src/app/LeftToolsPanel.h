#include "ToolPanelSurface.h"
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <QButtonGroup>
#include <QFrame>
#include <QMouseEvent>
#include "VectorIcons.h"

namespace UI {

enum class CanvasTool {
    Edit,
    Cutter,
    Selection,
    Reroute,
    DollyZoom,
    Arrow,
    Text,
    Rectangle
};

class LeftToolsPanel : public ToolPanelSurface {
    Q_OBJECT

public:
    explicit LeftToolsPanel(QWidget* parent = nullptr);
    ~LeftToolsPanel() override = default;

    CanvasTool getActiveTool() const { return m_activeTool; }
    void setActiveTool(CanvasTool tool);

    void setTopLimit(int topLimitY) { m_topLimitY = topLimitY; }
    void setBottomLimit(int bottomLimitY);
    void clampPosition(int parentHeight, int bottomLimitY);
    int getCurrentY() const { return m_savedY; }
    // Modern style: docks to the left window edge (flushLeft), shows the pin button, auto-hides.
    void applyToolbarStyle(bool flushLeft);

signals:
    void toolChanged(CanvasTool tool);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void setupUi();
    QPushButton* createToolButton(IconType iconType, const QString& tooltip, const QString& shortcut, CanvasTool tool);

    CanvasTool m_activeTool{CanvasTool::Edit};
    QButtonGroup* m_buttonGroup{nullptr};

    // Dragging along vertical rail
    bool m_isDragging{false};
    int m_dragStartGlobalY{0};
    int m_dragStartPanelY{0};
    int m_savedY{16};
    int m_bottomLimitY{0};
    int m_topLimitY{16};
    QFrame* m_handlePill{nullptr};
    QPushButton* m_pinBtn{nullptr};
    std::function<void()> m_refreshPin;
};

} // namespace UI
