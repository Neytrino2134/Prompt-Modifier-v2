#pragma once
#include <QPlainTextEdit>
#include <memory>
#include "../canvas/NodeEntity.h"

namespace UI {
class CanvasWidget;
// One live native text control over the retained D3D canvas. No widget per node.
class NodeTextOverlay final : public QPlainTextEdit {
public:
    explicit NodeTextOverlay(CanvasWidget* canvas);
    void attach(std::shared_ptr<Canvas::NodeEntity> node);
    void syncGeometry();
    std::shared_ptr<Canvas::NodeEntity> attachedNode() const { return m_node; }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    CanvasWidget* m_canvas;
    std::shared_ptr<Canvas::NodeEntity> m_node;
    float m_styleZoom{-1};
    bool m_forwardingPan{false};
};
}
