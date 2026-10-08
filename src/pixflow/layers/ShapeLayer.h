#pragma once

#include "Layer.h"
#include <QColor>
#include <QPen>

namespace QuickCanvas {

enum class ShapeType {
    Rectangle,
    Ellipse,
    Line,
    Arrow
};

class ShapeLayer : public Layer {
public:
    ShapeLayer(const QString& name, ShapeType shapeType, const QRectF& rect);
    ~ShapeLayer() override = default;

    ShapeType getShapeType() const { return m_shapeType; }
    void setShapeType(ShapeType type) { m_shapeType = type; }

    QRectF getRect() const { return m_rect; }
    void setRect(const QRectF& rect) { m_rect = rect; }

    QColor getFillColor() const { return m_fillColor; }
    void setFillColor(const QColor& color) { m_fillColor = color; }

    QColor getStrokeColor() const { return m_strokeColor; }
    void setStrokeColor(const QColor& color) { m_strokeColor = color; }

    double getStrokeWidth() const { return m_strokeWidth; }
    void setStrokeWidth(double width) { m_strokeWidth = width; }

    double getCornerRadius() const { return m_cornerRadius; }
    void setCornerRadius(double radius) { m_cornerRadius = radius; }

    void render(QPainter& painter) const override;
    QRectF getBounds() const override;
    std::unique_ptr<Layer> clone() const override;

    QJsonObject toJson() const override;
    bool fromJson(const QJsonObject& json) override;

private:
    void renderArrow(QPainter& painter, const QPointF& start, const QPointF& end) const;

    ShapeType m_shapeType;
    QRectF m_rect;
    QColor m_fillColor{QColor(0, 120, 215, 60)};
    QColor m_strokeColor{QColor(0, 120, 215, 255)};
    double m_strokeWidth{3.0};
    double m_cornerRadius{8.0};
};

} // namespace QuickCanvas
