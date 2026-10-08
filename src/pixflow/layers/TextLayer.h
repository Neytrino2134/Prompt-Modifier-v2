#pragma once

#include "Layer.h"
#include <QFont>
#include <QColor>

namespace QuickCanvas {

class TextLayer : public Layer {
public:
    explicit TextLayer(const QString& name, const QString& text = "Sample Text");
    ~TextLayer() override = default;

    QString getText() const { return m_text; }
    void setText(const QString& text) { m_text = text; }

    QFont getFont() const { return m_font; }
    void setFont(const QFont& font) { m_font = font; }

    QColor getTextColor() const { return m_textColor; }
    void setTextColor(const QColor& color) { m_textColor = color; }

    bool hasOutline() const { return m_hasOutline; }
    void setHasOutline(bool enable) { m_hasOutline = enable; }

    QColor getOutlineColor() const { return m_outlineColor; }
    void setOutlineColor(const QColor& color) { m_outlineColor = color; }

    double getOutlineWidth() const { return m_outlineWidth; }
    void setOutlineWidth(double width) { m_outlineWidth = width; }

    Qt::Alignment getAlignment() const { return m_alignment; }
    void setAlignment(Qt::Alignment alignment) { m_alignment = alignment; }

    void render(QPainter& painter) const override;
    QRectF getBounds() const override;
    std::unique_ptr<Layer> clone() const override;

    QJsonObject toJson() const override;
    bool fromJson(const QJsonObject& json) override;

private:
    QString m_text;
    QFont m_font{"Segoe UI", 24, QFont::Bold};
    QColor m_textColor{Qt::white};
    bool m_hasOutline{false};
    QColor m_outlineColor{Qt::black};
    double m_outlineWidth{2.0};
    Qt::Alignment m_alignment{Qt::AlignLeft | Qt::AlignTop};
};

} // namespace QuickCanvas
