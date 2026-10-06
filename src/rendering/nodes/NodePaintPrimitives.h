#pragma once
#include "NodePaintContext.h"
#include <QFont>

namespace Rendering::Nodes {
void renderNodeTextField(QPainter& painter, const Canvas::NodeEntity& node,
                         const std::string& fieldKey, const Canvas::CanvasTextController* textController);
QFont makeNodeFont(float pointSize, QFont::Weight weight = QFont::Normal);
QString getModelDisplayName(const std::string& modelId);
void drawHeaderIcon(QPainter& painter, float cx, float cy, int iconIndex, const QColor& color);
void drawImageActionBar(QPainter& painter, const QRectF& imageContainer, int hoveredButton);
} // namespace Rendering::Nodes
