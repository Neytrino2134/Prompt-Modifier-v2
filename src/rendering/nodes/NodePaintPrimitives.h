#pragma once
#include "NodePaintContext.h"
#include <QFont>

namespace Rendering::Nodes {
void renderNodeTextField(QPainter& painter, const Canvas::NodeEntity& node,
                         const std::string& fieldKey, const Canvas::CanvasTextController* textController);
QFont makeNodeFont(float pointSize, QFont::Weight weight = QFont::Normal);
QString getModelDisplayName(const std::string& modelId);
void drawHeaderIcon(QPainter& painter, float cx, float cy, int iconIndex, const QColor& color);
QRectF drawOriginalImagePreview(const NodePaintContext& context, const QImage& image,
                               const QString& path, const QRectF& container);
void drawImageActionBar(QPainter& painter, const QRectF& imageContainer, int hoveredButton);
} // namespace Rendering::Nodes
