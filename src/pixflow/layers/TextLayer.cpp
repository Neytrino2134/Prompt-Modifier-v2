#include "TextLayer.h"
#include <QFontMetrics>
#include <QPainterPath>

namespace QuickCanvas {

TextLayer::TextLayer(const QString& name, const QString& text)
    : Layer(name, LayerType::Text), m_text(text) {}

void TextLayer::render(QPainter& painter) const {
    if (!m_visible || m_text.isEmpty() || m_opacity <= 0.0) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setCompositionMode(BlendModes::toCompositionMode(m_blendMode));
    painter.setOpacity(painter.opacity() * m_opacity * m_fillOpacity);

    painter.translate(m_position);
    if (m_rotation != 0.0) {
        painter.rotate(m_rotation);
    }
    if (m_scale.x() != 1.0 || m_scale.y() != 1.0) {
        painter.scale(m_scale.x(), m_scale.y());
    }

    painter.setFont(m_font);

    QFontMetrics fm(m_font);
    QRect textRect = fm.boundingRect(QRect(0, 0, 10000, 10000), m_alignment, m_text);

    if (m_hasOutline && m_outlineWidth > 0) {
        QPainterPath path;
        path.addText(0, fm.ascent(), m_font, m_text);
        
        QPen pen(m_outlineColor, m_outlineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.strokePath(path, pen);
        painter.fillPath(path, m_textColor);
    } else {
        painter.setPen(m_textColor);
        painter.drawText(QRect(0, 0, textRect.width() + 10, textRect.height() + 10), m_alignment, m_text);
    }

    painter.restore();
}

QRectF TextLayer::getBounds() const {
    QFontMetrics fm(m_font);
    QRect rect = fm.boundingRect(QRect(0, 0, 10000, 10000), m_alignment, m_text);
    qreal extra = m_hasOutline ? m_outlineWidth * 2 : 0;
    qreal w = (rect.width() + extra + 10) * m_scale.x();
    qreal h = (rect.height() + extra + 10) * m_scale.y();
    return QRectF(m_position.x(), m_position.y(), w, h);
}

std::unique_ptr<Layer> TextLayer::clone() const {
    auto copy = std::make_unique<TextLayer>(m_name, m_text);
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
    copy->setFont(m_font);
    copy->setTextColor(m_textColor);
    copy->setHasOutline(m_hasOutline);
    copy->setOutlineColor(m_outlineColor);
    copy->setOutlineWidth(m_outlineWidth);
    copy->setAlignment(m_alignment);
    return copy;
}

QJsonObject TextLayer::toJson() const {
    QJsonObject json = Layer::toJson();
    json["text"] = m_text;
    json["fontFamily"] = m_font.family();
    json["fontSize"] = m_font.pointSize();
    json["fontWeight"] = m_font.weight();
    json["fontItalic"] = m_font.italic();
    json["textColor"] = m_textColor.name(QColor::HexArgb);
    json["hasOutline"] = m_hasOutline;
    json["outlineColor"] = m_outlineColor.name(QColor::HexArgb);
    json["outlineWidth"] = m_outlineWidth;
    json["alignment"] = static_cast<int>(m_alignment);
    return json;
}

bool TextLayer::fromJson(const QJsonObject& json) {
    if (!Layer::fromJson(json)) return false;
    if (json.contains("text")) m_text = json["text"].toString();
    if (json.contains("fontFamily") && json.contains("fontSize")) {
        m_font.setFamily(json["fontFamily"].toString());
        m_font.setPointSize(json["fontSize"].toInt(24));
        m_font.setWeight(static_cast<QFont::Weight>(json["fontWeight"].toInt(QFont::Normal)));
        m_font.setItalic(json["fontItalic"].toBool(false));
    }
    if (json.contains("textColor")) m_textColor = QColor(json["textColor"].toString());
    if (json.contains("hasOutline")) m_hasOutline = json["hasOutline"].toBool();
    if (json.contains("outlineColor")) m_outlineColor = QColor(json["outlineColor"].toString());
    if (json.contains("outlineWidth")) m_outlineWidth = json["outlineWidth"].toDouble(2.0);
    if (json.contains("alignment")) m_alignment = static_cast<Qt::Alignment>(json["alignment"].toInt());
    return true;
}

} // namespace QuickCanvas
