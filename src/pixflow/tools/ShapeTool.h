#pragma once

#include "ITool.h"
#include <QPointF>
#include <QRectF>
#include "../layers/ShapeLayer.h"

namespace QuickCanvas {

class ToolManager;

class ShapeTool : public ITool {
public:
    ShapeTool(ToolManager* toolManager, ShapeType shapeType);
    ~ShapeTool() override = default;

    ToolType getType() const override;
    QString getName() const override;
    QString getLocalizedName() const override;
    QString getShortcut() const override;

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;

private:
    ToolManager* m_toolManager;
    ShapeType m_shapeType;
    bool m_isDrawing{false};
    QPointF m_startPos;
    QPointF m_currentPos;
};

} // namespace QuickCanvas
