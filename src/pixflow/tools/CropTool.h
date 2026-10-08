#pragma once

#include "ITool.h"
#include <QRectF>

namespace QuickCanvas {

class CropTool : public ITool {
public:
    CropTool() = default;
    ~CropTool() override = default;

    ToolType getType() const override { return ToolType::Crop; }
    QString getName() const override { return "Crop"; }
    QString getLocalizedName() const override { return "Обрезка"; }
    QString getShortcut() const override { return "C"; }

    void onActivate(Document* doc) override;
    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void keyPress(Document* doc, QKeyEvent* event) override;
    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;

    void applyCrop(Document* doc);

private:
    bool m_isAdjusting{false};
    QRectF m_cropRect;
    QPointF m_startPos;
};

} // namespace QuickCanvas
