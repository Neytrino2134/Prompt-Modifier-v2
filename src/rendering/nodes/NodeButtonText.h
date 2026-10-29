#pragma once
#include <QDateTime>
#include <QFontMetricsF>
#include <QPainter>
#include <algorithm>

namespace Rendering::Nodes {
// Set when a hovered button's overflowing text was drawn mid-scroll, with that button's area in the
// painter's device coordinates. The node renderer then refreshes only this area on later frames.
inline bool buttonTextScrolling = false;
inline QRectF buttonTextScrollRect;
// Fits button text: centered when it fits, elided otherwise; hovered overflow scrolls left, pauses, then back.
inline void drawButtonText(QPainter &p, const QRectF &rect, const QString &text, bool hover) {
    const QFontMetricsF metrics(p.font());
    const double available = rect.width();
    const double textWidth = metrics.horizontalAdvance(text);
    if (textWidth <= available) {
        p.drawText(rect, Qt::AlignCenter, text);
        return;
    }
    if (!hover) {
        p.drawText(rect, Qt::AlignVCenter | Qt::AlignLeft, metrics.elidedText(text, Qt::ElideRight, available));
        return;
    }
    buttonTextScrolling = true;
    buttonTextScrollRect = buttonTextScrollRect.united(p.transform().mapRect(rect));
    const double overflow = textWidth - available;
    const double travelMs = std::max(400.0, overflow / 45.0 * 1000.0), pauseMs = 700.0;
    const double cycle = 2 * (travelMs + pauseMs);
    const double t = double(QDateTime::currentMSecsSinceEpoch() % qint64(cycle));
    double progress;
    if (t < pauseMs) progress = 0;
    else if (t < pauseMs + travelMs) progress = (t - pauseMs) / travelMs;
    else if (t < 2 * pauseMs + travelMs) progress = 1;
    else progress = 1 - (t - 2 * pauseMs - travelMs) / travelMs;
    p.save();
    p.setClipRect(rect);
    p.drawText(QRectF(rect.x() - overflow * progress, rect.y(), textWidth + 4, rect.height()),
               Qt::AlignVCenter | Qt::AlignLeft, text);
    p.restore();
}
} // namespace Rendering::Nodes
