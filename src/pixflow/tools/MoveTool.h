#pragma once

#include "ITool.h"
#include <QPointF>
#include <QRectF>

namespace QuickCanvas {

class MoveTool : public ITool {
public:
    MoveTool() = default;
    ~MoveTool() override = default;

    ToolType getType() const override { return ToolType::Move; }
    QString getName() const override { return "Move"; }
    QString getLocalizedName() const override { return "Перемещение"; }
    QString getShortcut() const override { return "V"; }
    QCursor getCursor() const override { return Qt::SizeAllCursor; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) override;

    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;

private:
    bool m_isDragging{false};
    QPointF m_dragStartPos;
    QPointF m_layerInitialPos;
    int m_activeHandle{-1}; // -1: body, 0..7: handles
};

} // namespace QuickCanvas
