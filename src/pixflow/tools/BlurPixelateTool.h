#pragma once

#include "ITool.h"
#include <QPointF>
#include <QRectF>
#include <QImage>

namespace QuickCanvas {

enum class CensorMode {
    Blur,
    Pixelate
};

class BlurPixelateTool : public ITool {
public:
    explicit BlurPixelateTool(CensorMode mode);
    ~BlurPixelateTool() override = default;

    ToolType getType() const override { return m_mode == CensorMode::Blur ? ToolType::Blur : ToolType::Pixelate; }
    QString getName() const override { return m_mode == CensorMode::Blur ? "Blur" : "Pixelate"; }
    QString getLocalizedName() const override { return m_mode == CensorMode::Blur ? "Размытие" : "Пикселизация"; }
    QString getShortcut() const override { return m_mode == CensorMode::Blur ? "Ctrl+B" : "Ctrl+P"; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void drawOverlay(const Document* doc, QPainter& painter, double zoom) const override;

    static void applyBlur(QImage& img, const QRect& rect, int radius = 10);
    static void applyPixelate(QImage& img, const QRect& rect, int blockSize = 12);

private:
    CensorMode m_mode;
    bool m_isSelecting{false};
    QPointF m_startPos;
    QPointF m_currentPos;
};

} // namespace QuickCanvas
