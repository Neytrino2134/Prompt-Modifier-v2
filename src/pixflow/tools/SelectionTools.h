#pragma once

#include "ITool.h"
#include "../selection/SelectionMask.h"
#include <QPointF>
#include <QRectF>
#include <QPolygonF>
#include <memory>

namespace QuickCanvas {

class BitmapLayer;

enum class SelectionDragAction {
    None,
    Creating,
    MovingBoundary,
    MovingContent,
    CopyingContent
};

// Base class for selection tools with move boundary / cut / copy interaction
class SelectionToolBase : public ITool {
public:
    SelectionToolBase() = default;
    ~SelectionToolBase() override = default;

    QCursor getCursor() const override { return Qt::CrossCursor; }

protected:
    bool handleSelectionPress(Document* doc, const QPointF& docPos, QMouseEvent* event);
    bool handleSelectionMove(Document* doc, const QPointF& docPos, QMouseEvent* event);
    bool handleSelectionRelease(Document* doc, const QPointF& docPos, QMouseEvent* event);

    SelectionDragAction m_dragAction{SelectionDragAction::None};
    QPointF m_pressDocPos;
    QPointF m_startPos;
    QPointF m_currentPos;
    bool m_hasMoved{false};

    SelectionMask m_initialMask;
    std::shared_ptr<BitmapLayer> m_floatingLayer;
    QPointF m_initialLayerPos;
};

// Rectangular Selection Tool
class RectangularSelectTool : public SelectionToolBase {
public:
    RectangularSelectTool() = default;
    ~RectangularSelectTool() override = default;

    ToolType getType() const override { return ToolType::SelectRect; }
    QString getName() const override { return "Rectangular Selection"; }
    QString getLocalizedName() const override { return "Выделение области"; }
    QString getShortcut() const override { return "M"; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;
};

// Elliptical Selection Tool
class EllipticalSelectTool : public SelectionToolBase {
public:
    EllipticalSelectTool() = default;
    ~EllipticalSelectTool() override = default;

    ToolType getType() const override { return ToolType::SelectEllipse; }
    QString getName() const override { return "Elliptical Selection"; }
    QString getLocalizedName() const override { return "Овальное выделение"; }
    QString getShortcut() const override { return "Shift+M"; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;
};

// Lasso Tool (Freehand)
class LassoTool : public SelectionToolBase {
public:
    LassoTool() = default;
    ~LassoTool() override = default;

    ToolType getType() const override { return ToolType::Lasso; }
    QString getName() const override { return "Lasso"; }
    QString getLocalizedName() const override { return "Лассо"; }
    QString getShortcut() const override { return "L"; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;

private:
    QPolygonF m_polygon;
};

// Polygonal Lasso Tool
class PolygonalLassoTool : public SelectionToolBase {
public:
    PolygonalLassoTool() = default;
    ~PolygonalLassoTool() override = default;

    ToolType getType() const override { return ToolType::PolygonalLasso; }
    QString getName() const override { return "Polygonal Lasso"; }
    QString getLocalizedName() const override { return "Прямолинейное лассо"; }
    QString getShortcut() const override { return "Shift+L"; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseDoubleClick(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void keyPress(Document* doc, QKeyEvent* event) override;
    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;

private:
    void finishPolygon(Document* doc);

    bool m_isActive{false};
    QPolygonF m_points;
    QPointF m_currentHoverPos;
};

} // namespace QuickCanvas
