#pragma once

#include "Layer.h"
#include <QImage>

namespace QuickCanvas {

class BitmapLayer : public Layer {
public:
    explicit BitmapLayer(const QString& name, const QImage& image = QImage());
    BitmapLayer(const QString& name, int width, int height);
    ~BitmapLayer() override = default;

    const QImage& getImage() const { return m_image; }
    QImage& getImage() { return m_image; }
    void setImage(const QImage& image);

    void render(QPainter& painter) const override;
    QRectF getBounds() const override;
    std::unique_ptr<Layer> clone() const override;

    QJsonObject toJson() const override;
    bool fromJson(const QJsonObject& json) override;

    void clearArea(const QRect& rect);
    void applyMask(const QImage& alphaMask);

private:
    QImage m_image;
};

} // namespace QuickCanvas
