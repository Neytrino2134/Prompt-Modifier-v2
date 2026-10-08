#include "BitmapLayer.h"
#include <QBuffer>
#include <QByteArray>

namespace QuickCanvas {

BitmapLayer::BitmapLayer(const QString& name, const QImage& image)
    : Layer(name, LayerType::Bitmap) {
    if (!image.isNull()) {
        if (image.format() != QImage::Format_ARGB32_Premultiplied) {
            m_image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        } else {
            m_image = image;
        }
    }
}

BitmapLayer::BitmapLayer(const QString& name, int width, int height)
    : Layer(name, LayerType::Bitmap) {
    if (width > 0 && height > 0) {
        m_image = QImage(width, height, QImage::Format_ARGB32_Premultiplied);
        m_image.fill(Qt::transparent);
    }
}

void BitmapLayer::setImage(const QImage& image) {
    if (image.format() != QImage::Format_ARGB32_Premultiplied) {
        m_image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    } else {
        m_image = image;
    }
}

void BitmapLayer::render(QPainter& painter) const {
    if (!m_visible || m_image.isNull() || m_opacity <= 0.0) {
        return;
    }

    painter.save();
    
    // Apply layer blend mode and opacity
    painter.setCompositionMode(BlendModes::toCompositionMode(m_blendMode));
    painter.setOpacity(painter.opacity() * m_opacity * m_fillOpacity);
    
    // Apply position & transform
    painter.translate(m_position);
    if (m_rotation != 0.0) {
        painter.rotate(m_rotation);
    }
    if (m_scale.x() != 1.0 || m_scale.y() != 1.0) {
        painter.scale(m_scale.x(), m_scale.y());
    }

    painter.drawImage(0, 0, m_image);
    painter.restore();
}

QRectF BitmapLayer::getBounds() const {
    if (m_image.isNull()) {
        return QRectF(m_position, QSizeF(0, 0));
    }
    qreal w = m_image.width() * m_scale.x();
    qreal h = m_image.height() * m_scale.y();
    return QRectF(m_position.x(), m_position.y(), w, h);
}

std::unique_ptr<Layer> BitmapLayer::clone() const {
    auto copy = std::make_unique<BitmapLayer>(m_name, m_image.copy());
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
    return copy;
}

void BitmapLayer::clearArea(const QRect& rect) {
    if (m_image.isNull() || rect.isEmpty() || isPixelsLocked()) return;
    
    QRect intersect = rect.intersected(m_image.rect());
    if (intersect.isEmpty()) return;

    QPainter p(&m_image);
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.fillRect(intersect, Qt::transparent);
    p.end();
}

void BitmapLayer::applyMask(const QImage& alphaMask) {
    if (m_image.isNull() || alphaMask.isNull() || isPixelsLocked()) return;

    QImage mask = alphaMask;
    if (mask.size() != m_image.size()) {
        mask = mask.scaled(m_image.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    for (int y = 0; y < m_image.height(); ++y) {
        auto* lineDst = reinterpret_cast<QRgb*>(m_image.scanLine(y));
        for (int x = 0; x < m_image.width(); ++x) {
            QRgb srcPixel = lineDst[x];
            int maskAlpha = qGray(mask.pixel(x, y));
            int oldAlpha = qAlpha(srcPixel);
            int newAlpha = (oldAlpha * maskAlpha) / 255;
            lineDst[x] = qRgba(
                (qRed(srcPixel) * maskAlpha) / 255,
                (qGreen(srcPixel) * maskAlpha) / 255,
                (qBlue(srcPixel) * maskAlpha) / 255,
                newAlpha
            );
        }
    }
}

QJsonObject BitmapLayer::toJson() const {
    QJsonObject json = Layer::toJson();
    if (!m_image.isNull()) {
        QByteArray ba;
        QBuffer buffer(&ba);
        buffer.open(QIODevice::WriteOnly);
        m_image.save(&buffer, "PNG");
        json["imageData"] = QString::fromLatin1(ba.toBase64());
        json["width"] = m_image.width();
        json["height"] = m_image.height();
    }
    return json;
}

bool BitmapLayer::fromJson(const QJsonObject& json) {
    if (!Layer::fromJson(json)) return false;
    if (json.contains("imageData")) {
        QByteArray ba = QByteArray::fromBase64(json["imageData"].toString().toLatin1());
        m_image.loadFromData(ba, "PNG");
        if (m_image.format() != QImage::Format_ARGB32_Premultiplied) {
            m_image = m_image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }
    }
    return true;
}

} // namespace QuickCanvas
