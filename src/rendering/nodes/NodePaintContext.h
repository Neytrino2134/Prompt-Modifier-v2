#pragma once
#include "canvas/NodeEntity.h"
#include <QPainter>

namespace Canvas { class CanvasTextController; }

namespace Rendering::Nodes {
// A painter borrows the current node and QPainter. It owns no UI, GPU or scene state.
struct NodePaintContext {
    QPainter& painter;
    const Canvas::NodeEntity& node;
    const Canvas::CanvasTextController* textController;
    float width;
    float height;
    float headerHeight;
    float contentY;
    float contentWidth;
    float contentHeight;

    NodePaintContext(QPainter& painter, const Canvas::NodeEntity& node,
                     const Canvas::CanvasTextController* textController)
        : painter(painter), node(node), textController(textController),
          width(node.getBounds().width), height(node.getBounds().height),
          headerHeight(node.getHeaderHeight()), contentY(headerHeight + 6.0f),
          contentWidth(width - 20.0f), contentHeight(height - headerHeight - 16.0f) {}
};
} // namespace Rendering::Nodes
