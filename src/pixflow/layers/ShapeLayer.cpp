#include "ShapeLayer.h"
#include <QPainterPath>
#include <QtMath>

namespace QuickCanvas {

ShapeLayer::ShapeLayer(const QString& name, ShapeType shapeType, const QRectF& rect)
    : Layer(name, LayerType::Shape), m_shapeType(shapeType), m_rect(rect) {}

void ShapeLayer::render(QPainter& painter) const {
    if (!m_visible || m_rect.isEmpty() || m_opacity <= 0.0) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setCompositionMode(BlendModes::toCompositionMode(m_blendMode));
    painter.setOpacity(painter.opacity() * m_opacity * m_fillOpacity);

    painter.translate(m_position);
    if (m_rotation != 0.0) {
        painter.rotate(m_rotation);
    }
    if (m_scale.x() != 1.0 || m_scale.y() != 1.0) {
        painter.scale(m_scale.x(), m_scale.y());
    }

    QPen pen(m_strokeColor, m_strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    QBrush brush(m_fillColor);

    painter.setPen(pen);
    painter.setBrush(brush);

    switch (m_shapeType) {
        case ShapeType::Rectangle:
            if (m_cornerRadius > 0) {
                painter.drawRoundedRect(m_rect, m_cornerRadius, m_cornerRadius);
            } else {
                painter.drawRect(m_rect);
            }
            break;

        case ShapeType::Ellipse:
            painter.drawEllipse(m_rect);
            break;

        case ShapeType::Line:
            painter.drawLine(m_rect.topLeft(), m_rect.bottomRight());
            break;

        case ShapeType::Arrow:
            renderArrow(painter, m_rect.topLeft(), m_rect.bottomRight());
            break;
    }

    painter.restore();
}

void ShapeLayer::renderArrow(QPainter& painter, const QPointF& start, const QPointF& end) const {
    QLineF line(start, end);
    if (line.length() < 1.0) return;

    painter.drawLine(line);

    double angle = std::atan2(-line.dy(), line.dx());
    double arrowSize = std::clamp(line.length() * 0.25, 12.0, 32.0);

    QPointF arrowP1 = end - QPointF(sin(angle + M_PI / 3) * arrowSize,
                                    cos(angle + M_PI / 3) * arrowSize);
    QPointF arrowP2 = end - QPointF(sin(angle + M_PI - M_PI / 3) * arrowSize,
                                    cos(angle + M_PI - M_PI / 3) * arrowSize);

    QPolygonF arrowHead;
    arrowHead << end << arrowP1 << arrowP2;
    painter.setBrush(m_strokeColor);
    painter.drawPolygon(arrowHead);
}

QRectF ShapeLayer::getBounds() const {
    qreal halfPen = m_strokeWidth / 2.0;
    QRectF adj = m_rect.adjusted(-halfPen, -halfPen, halfPen, halfPen);
    return QRectF(m_position.x() + adj.x() * m_scale.x(),
                  m_position.y() + adj.y() * m_scale.y(),
                  adj.width() * m_scale.x(),
                  adj.height() * m_scale.y());
}

std::unique_ptr<Layer> ShapeLayer::clone() const {
    auto copy = std::make_unique<ShapeLayer>(m_name, m_shapeType, m_rect);
    copy->setId(QUuid::createUuid());
    copy->setVisible(m_visible);
    copy->setLocked(m_locked);
    copy->setPositionLocked(m_lockPosition);
    copy->setPixelsLocked(m_lockPixels);
    copy->setTransparencyLocked(m_lockTransparency);
    copy->setOpacity(m_opacity);
    copy->setFillOpacity(m_fillOpacity);
    copy->setBlendMode(m_blendMode);
    copy->setPosition(m_position);
    copy->setScale(m_scale);
    copy->setRotation(m_rotation);
    copy->setFillColor(m_fillColor);
    copy->setStrokeColor(m_strokeColor);
    copy->setStrokeWidth(m_strokeWidth);
    copy->setCornerRadius(m_cornerRadius);
    return copy;
}

QJsonObject ShapeLayer::toJson() const {
    QJsonObject json = Layer::toJson();
    json["shapeType"] = static_cast<int>(m_shapeType);
    json["rectX"] = m_rect.x();
    json["rectY"] = m_rect.y();
    json["rectW"] = m_rect.width();
    json["rectH"] = m_rect.height();
    json["fillColor"] = m_fillColor.name(QColor::HexArgb);
    json["strokeColor"] = m_strokeColor.name(QColor::HexArgb);
    json["strokeWidth"] = m_strokeWidth;
    json["cornerRadius"] = m_cornerRadius;
    return json;
}

bool ShapeLayer::fromJson(const QJsonObject& json) {
    if (!Layer::fromJson(json)) return false;
    if (json.contains("shapeType")) m_shapeType = static_cast<ShapeType>(json["shapeType"].toInt());
    if (json.contains("rectX") && json.contains("rectY") && json.contains("rectW") && json.contains("rectH")) {
        m_rect = QRectF(json["rectX"].toDouble(), json["rectY"].toDouble(),
                        json["rectW"].toDouble(), json["rectH"].toDouble());
    }
    if (json.contains("fillColor")) m_fillColor = QColor(json["fillColor"].toString());
    if (json.contains("strokeColor")) m_strokeColor = QColor(json["strokeColor"].toString());
    if (json.contains("strokeWidth")) m_strokeWidth = json["strokeWidth"].toDouble(3.0);
    if (json.contains("cornerRadius")) m_cornerRadius = json["cornerRadius"].toDouble(0.0);
    return true;
}

} // namespace QuickCanvas
