#pragma once

#include <QString>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QCursor>

namespace QuickCanvas {

class Document;
class CanvasWidget;

enum class ToolType {
    SelectRect,
    SelectEllipse,
    Lasso,
    PolygonalLasso,
    MagicWand,
    QuickSelect,
    Move,
    Brush,
    Eraser,
    FillBucket,
    Text,
    ShapeRect,
    ShapeEllipse,
    ShapeLine,
    ShapeArrow,
    Crop,
    Blur,
    Pixelate,
    ColorPicker,
    Hand,
    Zoom
};

class ITool {
public:
    virtual ~ITool() = default;

    virtual ToolType getType() const = 0;
    virtual QString getName() const = 0;
    virtual QString getLocalizedName() const = 0;
    virtual QString getShortcut() const = 0;
    virtual QCursor getCursor() const { return Qt::CrossCursor; }

    virtual void onActivate(Document* doc) { Q_UNUSED(doc); }
    virtual void onDeactivate(Document* doc) { Q_UNUSED(doc); }

    virtual void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) { Q_UNUSED(doc); Q_UNUSED(docPos); Q_UNUSED(event); }
    virtual void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) { Q_UNUSED(doc); Q_UNUSED(docPos); Q_UNUSED(event); }
    virtual void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) { Q_UNUSED(doc); Q_UNUSED(docPos); Q_UNUSED(event); }
    virtual void mouseDoubleClick(Document* doc, const QPointF& docPos, QMouseEvent* event) { Q_UNUSED(doc); Q_UNUSED(docPos); Q_UNUSED(event); }

    virtual void keyPress(Document* doc, QKeyEvent* event) { Q_UNUSED(doc); Q_UNUSED(event); }
    virtual void keyRelease(Document* doc, QKeyEvent* event) { Q_UNUSED(doc); Q_UNUSED(event); }

    virtual void drawOverlay(const Document* doc, QPainter& painter, double zoom) const { Q_UNUSED(doc); Q_UNUSED(painter); Q_UNUSED(zoom); }
};

} // namespace QuickCanvas
