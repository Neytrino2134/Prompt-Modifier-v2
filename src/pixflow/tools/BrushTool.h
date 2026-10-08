#pragma once

#include "ITool.h"
#include <QPointF>
#include <QImage>

namespace QuickCanvas {

class ToolManager;

class BrushTool : public ITool {
public:
    explicit BrushTool(ToolManager* toolManager);
    ~BrushTool() override = default;

    ToolType getType() const override { return ToolType::Brush; }
    QString getName() const override { return "Brush"; }
    QString getLocalizedName() const override { return "Кисть"; }
    QString getShortcut() const override { return "B"; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;

private:
    void drawSegment(Document* doc, const QPointF& p1, const QPointF& p2);

    ToolManager* m_toolManager;
    bool m_isPainting{false};
    QPointF m_lastPos;
    QPointF m_currentHoverPos;
    QImage m_strokeInitialImage;
};

} // namespace QuickCanvas
