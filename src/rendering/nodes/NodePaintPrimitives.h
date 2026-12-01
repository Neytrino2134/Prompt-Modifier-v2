#pragma once
#include "NodePaintContext.h"
#include <QFont>

namespace Rendering::Nodes {
void renderNodeTextField(QPainter& painter, const Canvas::NodeEntity& node,
                         const std::string& fieldKey, const Canvas::CanvasTextController* textController);
QFont makeNodeFont(float pointSize, QFont::Weight weight = QFont::Normal);
enum class PromptToolbarIcon { Library, Add, Trash, Refresh, Microphone, Detach };
void drawPromptToolbarIcon(QPainter& painter, const QRectF& button, PromptToolbarIcon icon);
QString getModelDisplayName(const std::string& modelId);
inline constexpr int kHeaderCopyIcon = 5;
void drawImageActionPill(QPainter& painter, const QRectF& rect);
void drawEmbedInImageInputIcon(QPainter& painter, const QPointF& center);
void drawHeaderIcon(QPainter& painter, float cx, float cy, int iconIndex, const QColor& color);
QRectF drawOriginalImagePreview(const NodePaintContext& context, const QImage& image,
                               const QString& path, const QRectF& container);
// withDetach adds a "detach to canvas" button before the clear button (Image Viewer).
void drawImageActionBar(QPainter& painter, const QRectF& imageContainer, int hoveredButton, bool withDetach = false);
} // namespace Rendering::Nodes
