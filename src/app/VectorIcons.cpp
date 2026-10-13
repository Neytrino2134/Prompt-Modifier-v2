#include "VectorIcons.h"
#include <QSvgRenderer>
#include <QPainter>
#include <QHash>

namespace UI {

QPixmap VectorIcons::getPixmap(IconType type, int size, const QString &color) {
    QString svg = getSvgTemplate(type);
    svg.replace("COLOR", color);

    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QSvgRenderer renderer(svg.toUtf8());
    renderer.render(&painter);

    return pix;
}

QIcon VectorIcons::get(IconType type, int size, const QString &normalColor, const QString &activeColor,
                       const QString &hoverColor) {
    static QHash<QString, QIcon> cache;
    const auto key =
        QString("%1/%2/%3/%4/%5").arg(int(type)).arg(size).arg(normalColor, activeColor, hoverColor);
    if (auto it = cache.constFind(key); it != cache.cend())
        return *it;
    QIcon icon;
    for (int scale : {1, 2, 3}) {
        const auto pix = [&](const QString &color) {
            auto result = getPixmap(type, size * scale, color);
            result.setDevicePixelRatio(scale);
            return result;
        };
        icon.addPixmap(pix(normalColor), QIcon::Normal, QIcon::Off);
        icon.addPixmap(pix(hoverColor), QIcon::Active, QIcon::Off);
        icon.addPixmap(pix(activeColor), QIcon::Normal, QIcon::On);
        icon.addPixmap(pix(activeColor), QIcon::Active, QIcon::On);
        icon.addPixmap(pix("#53677d"), QIcon::Disabled, QIcon::Off);
    }
    if (cache.size() > 512)
        cache.clear();
    cache.insert(key, icon);
    return icon;
}

} // namespace UI
