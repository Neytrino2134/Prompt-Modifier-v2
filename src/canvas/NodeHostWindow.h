#pragma once
#include "CanvasEntity.h"
#include "../rendering/HostSwapChain.h"
#include <QTimer>
#include <QWidget>

namespace UI {
class CanvasWidget;

// A detached node's own top-level window. The canvas renders the node into the window's swap
// chain and receives the window's input through CanvasWidget::routeHostWindowEvent.
class NodeHostWindow final : public QWidget {
  public:
    NodeHostWindow(CanvasWidget *canvas, Canvas::EntityId nodeId);
    Canvas::EntityId nodeId() const { return m_nodeId; }
    Rendering::HostSwapChain &swapChain() { return m_swapChain; }
    // Closing from the canvas (node removed or returned) must not return the node again.
    void closeSilently();

  protected:
    QPaintEngine *paintEngine() const override { return nullptr; }
    bool event(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

  private:
    // The window has no system frame: a thin band along its edges resizes it.
    Qt::Edges edgesAt(QPointF pos) const;
    CanvasWidget *m_canvas;
    Canvas::EntityId m_nodeId;
    Rendering::HostSwapChain m_swapChain;
    QTimer m_resizeSettle; // a live resize is over once sizes stop arriving
    bool m_silent{false};
};
} // namespace UI
