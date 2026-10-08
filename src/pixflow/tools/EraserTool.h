#pragma once

#include "ITool.h"
#include <QPointF>
#include <QImage>

namespace QuickCanvas {

class ToolManager;

class EraserTool : public ITool {
public:
    explicit EraserTool(ToolManager* toolManager);
    ~EraserTool() override = default;

    ToolType getType() const override { return ToolType::Eraser; }
    QString getName() const override { return "Eraser"; }
    QString getLocalizedName() const override { return "Ластик"; }
    QString getShortcut() const override { return "E"; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;

private:
    void eraseSegment(Document* doc, const QPointF& p1, const QPointF& p2);

    ToolManager* m_toolManager;
    bool m_isErasing{false};
    QPointF m_lastPos;
    QPointF m_currentHoverPos;
    QImage m_strokeInitialImage;
};

} // namespace QuickCanvas
