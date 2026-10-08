#pragma once

#include <QString>
#include <QUuid>
#include <QPointF>
#include <QRectF>
#include <QImage>
#include <QPainter>
#include <QJsonObject>
#include <memory>
#include "BlendModes.h"

namespace QuickCanvas {

enum class LayerType {
    Bitmap,
    Text,
    Shape,
    Group
};

class Layer {
public:
    explicit Layer(const QString& name, LayerType type);
    virtual ~Layer() = default;

    // Unique Identifier
    QUuid getId() const { return m_id; }
    void setId(const QUuid& id) { m_id = id; }

    // Layer metadata
    QString getName() const { return m_name; }
    void setName(const QString& name) { m_name = name; }

    LayerType getType() const { return m_type; }

    // Visibility and locking
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible) { m_visible = visible; }

    bool isLocked() const { return m_locked; }
    void setLocked(bool locked) { m_locked = locked; }

    bool isPositionLocked() const { return m_lockPosition || m_locked; }
    void setPositionLocked(bool locked) { m_lockPosition = locked; }

    bool isPixelsLocked() const { return m_lockPixels || m_locked; }
    void setPixelsLocked(bool locked) { m_lockPixels = locked; }

    bool isTransparencyLocked() const { return m_lockTransparency || m_locked; }
    void setTransparencyLocked(bool locked) { m_lockTransparency = locked; }

    // Opacity & Blending
    double getOpacity() const { return m_opacity; }
    void setOpacity(double opacity) { m_opacity = std::clamp(opacity, 0.0, 1.0); }

    double getFillOpacity() const { return m_fillOpacity; }
    void setFillOpacity(double fill) { m_fillOpacity = std::clamp(fill, 0.0, 1.0); }

    BlendMode getBlendMode() const { return m_blendMode; }
    void setBlendMode(BlendMode mode) { m_blendMode = mode; }

    // Transformation
    QPointF getPosition() const { return m_position; }
    void setPosition(const QPointF& pos) { m_position = pos; }

    QPointF getScale() const { return m_scale; }
    void setScale(const QPointF& scale) { m_scale = scale; }

    double getRotation() const { return m_rotation; }
    void setRotation(double degrees) { m_rotation = degrees; }

    QTransform getTransform() const;

    // Virtual interfaces
    virtual void render(QPainter& painter) const = 0;
    virtual QRectF getBounds() const = 0;
    virtual std::unique_ptr<Layer> clone() const = 0;
    virtual QJsonObject toJson() const;
    virtual bool fromJson(const QJsonObject& json);
    virtual QImage renderToImage() const;
    virtual QImage getThumbnail(const QSize& size) const;

protected:
    QUuid m_id;
    QString m_name;
    LayerType m_type;
    bool m_visible{true};
    bool m_locked{false};
    bool m_lockPosition{false};
    bool m_lockPixels{false};
    bool m_lockTransparency{false};
    double m_opacity{1.0};
    double m_fillOpacity{1.0};
    BlendMode m_blendMode{BlendMode::Normal};
    QPointF m_position{0, 0};
    QPointF m_scale{1.0, 1.0};
    double m_rotation{0.0};
};

} // namespace QuickCanvas
