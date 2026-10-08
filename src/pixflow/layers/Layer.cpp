#include "Layer.h"
#include <QJsonDocument>

namespace QuickCanvas {

Layer::Layer(const QString& name, LayerType type)
    : m_id(QUuid::createUuid()), m_name(name), m_type(type) {}

QTransform Layer::getTransform() const {
    QTransform transform;
    transform.translate(m_position.x(), m_position.y());
    if (m_rotation != 0.0) {
        transform.rotate(m_rotation);
    }
    if (m_scale.x() != 1.0 || m_scale.y() != 1.0) {
        transform.scale(m_scale.x(), m_scale.y());
    }
    return transform;
}

QImage Layer::renderToImage() const {
    QRectF bounds = getBounds();
    if (bounds.width() <= 0 || bounds.height() <= 0) {
        return QImage();
    }

    QImage img(bounds.size().toSize(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.translate(-bounds.topLeft());
    render(painter);
    painter.end();

    return img;
}

QImage Layer::getThumbnail(const QSize& size) const {
    QImage full = renderToImage();
    if (full.isNull()) {
        QImage placeholder(size, QImage::Format_ARGB32_Premultiplied);
        placeholder.fill(QColor(40, 40, 45));
        return placeholder;
    }
    return full.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

QJsonObject Layer::toJson() const {
    QJsonObject json;
    json["id"] = m_id.toString();
    json["name"] = m_name;
    json["type"] = static_cast<int>(m_type);
    json["visible"] = m_visible;
    json["locked"] = m_locked;
    json["lockPosition"] = m_lockPosition;
    json["lockPixels"] = m_lockPixels;
    json["lockTransparency"] = m_lockTransparency;
    json["opacity"] = m_opacity;
    json["fillOpacity"] = m_fillOpacity;
    json["blendMode"] = BlendModes::getModeName(m_blendMode);
    json["posX"] = m_position.x();
    json["posY"] = m_position.y();
    json["scaleX"] = m_scale.x();
    json["scaleY"] = m_scale.y();
    json["rotation"] = m_rotation;
    return json;
}

bool Layer::fromJson(const QJsonObject& json) {
    if (json.contains("id")) m_id = QUuid::fromString(json["id"].toString());
    if (json.contains("name")) m_name = json["name"].toString();
    if (json.contains("visible")) m_visible = json["visible"].toBool();
    if (json.contains("locked")) m_locked = json["locked"].toBool();
    if (json.contains("lockPosition")) m_lockPosition = json["lockPosition"].toBool();
    if (json.contains("lockPixels")) m_lockPixels = json["lockPixels"].toBool();
    if (json.contains("lockTransparency")) m_lockTransparency = json["lockTransparency"].toBool();
    if (json.contains("opacity")) m_opacity = json["opacity"].toDouble(1.0);
    if (json.contains("fillOpacity")) m_fillOpacity = json["fillOpacity"].toDouble(1.0);
    if (json.contains("blendMode")) m_blendMode = BlendModes::fromString(json["blendMode"].toString());
    if (json.contains("posX") && json.contains("posY")) {
        m_position = QPointF(json["posX"].toDouble(), json["posY"].toDouble());
    }
    if (json.contains("scaleX") && json.contains("scaleY")) {
        m_scale = QPointF(json["scaleX"].toDouble(1.0), json["scaleY"].toDouble(1.0));
    }
    if (json.contains("rotation")) m_rotation = json["rotation"].toDouble();
    return true;
}

} // namespace QuickCanvas
