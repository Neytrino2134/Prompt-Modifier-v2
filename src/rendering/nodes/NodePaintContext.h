#pragma once
#include "canvas/NodeEntity.h"
#include <QPainter>
#include <functional>

namespace Canvas { class CanvasTextController; }

namespace Rendering::Nodes {
// A painter borrows the current node and QPainter. It owns no UI, GPU or scene state.
using ImagePreviewSink = std::function<bool(const QImage&, const QString&, const QRectF&, const QColor&)>;

struct NodePaintContext {
    QPainter& painter;
    const Canvas::NodeEntity& node;
    const Canvas::CanvasTextController* textController;
    const ImagePreviewSink* imagePreviewSink;
    float width;
    float height;
    float headerHeight;
    float contentY;
    float contentWidth;
    float contentHeight;

    NodePaintContext(QPainter& painter, const Canvas::NodeEntity& node,
                     const Canvas::CanvasTextController* textController, const ImagePreviewSink* imagePreviewSink = nullptr)
        : painter(painter), node(node), textController(textController), imagePreviewSink(imagePreviewSink),
          width(node.getBounds().width), height(node.getBounds().height),
          headerHeight(node.getHeaderHeight()), contentY(headerHeight + 6.0f),
          contentWidth(width - 20.0f), contentHeight(height - headerHeight - 16.0f) {}
};
} // namespace Rendering::Nodes
