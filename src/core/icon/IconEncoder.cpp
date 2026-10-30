#include "IconEncoder.h"
#include <QBuffer>
#include <QPainter>
#include <QSaveFile>
#include <algorithm>
#include <cstring>

namespace Core::Icon {
namespace {
void appendLE(QByteArray& out, quint32 value, int bytes) {
    for (int i = 0; i < bytes; ++i)
        out.append(char((value >> (8 * i)) & 0xff));
}

// 3x3 unsharp mask on premultiplied pixels; channels never exceed alpha.
QImage unsharp(const QImage& input, float amount) {
    QImage src = input.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImage out = src;
    const int w = src.width(), h = src.height();
    for (int y = 0; y < h; ++y) {
        const auto* up = reinterpret_cast<const QRgb*>(src.constScanLine(std::max(0, y - 1)));
        const auto* mid = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        const auto* down = reinterpret_cast<const QRgb*>(src.constScanLine(std::min(h - 1, y + 1)));
        auto* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int xl = std::max(0, x - 1), xr = std::min(w - 1, x + 1);
            const QRgb px[4] = {mid[xl], mid[xr], up[x], down[x]};
            const int alpha = qAlpha(mid[x]);
            int c[3] = {qRed(mid[x]), qGreen(mid[x]), qBlue(mid[x])};
            for (int k = 0; k < 3; ++k) {
                int sum = 0;
                for (QRgb p : px)
                    sum += k == 0 ? qRed(p) : k == 1 ? qGreen(p) : qBlue(p);
                const float value = c[k] + amount * (c[k] - sum / 4.0f);
                c[k] = std::clamp(int(value + 0.5f), 0, alpha);
            }
            dst[x] = qRgba(c[0], c[1], c[2], alpha);
        }
    }
    return out;
}

QByteArray bmpEntry(const QImage& image) {
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    const int size = argb.width();
    QByteArray data;
    appendLE(data, 40, 4);                  // BITMAPINFOHEADER
    appendLE(data, quint32(size), 4);
    appendLE(data, quint32(size * 2), 4);   // XOR bitmap + AND mask
    appendLE(data, 1, 2);
    appendLE(data, 32, 2);
    appendLE(data, 0, 4);
    appendLE(data, 0, 4);
    for (int i = 0; i < 4; ++i)
        appendLE(data, 0, 4);
    for (int y = size - 1; y >= 0; --y) {   // bottom-up BGRA
        const auto* line = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
        for (int x = 0; x < size; ++x) {
            data.append(char(qBlue(line[x])));
            data.append(char(qGreen(line[x])));
            data.append(char(qRed(line[x])));
            data.append(char(qAlpha(line[x])));
        }
    }
    const int maskRow = ((size + 31) / 32) * 4;
    data.append(QByteArray(maskRow * size, '\0'));  // alpha channel carries transparency
    return data;
}
}

QImage renderSize(const QImage& source, int size, bool sharpen) {
    QImage canvas(size, size, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    if (source.isNull())
        return canvas;
    QImage current = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int longSide = std::max(current.width(), current.height());
    if (longSide != size) {
        while (std::max(current.width(), current.height()) >= size * 2)
            current = current.scaled(std::max(1, current.width() / 2), std::max(1, current.height() / 2),
                                     Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        current = current.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    {
        QPainter painter(&canvas);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage((size - current.width()) / 2, (size - current.height()) / 2, current);
    }
    if (sharpen && size <= 48 && longSide != size)
        canvas = unsharp(canvas, size <= 32 ? 0.45f : 0.3f);
    return canvas.convertToFormat(QImage::Format_ARGB32);
}

QByteArray encodeIco(const QMap<int, QImage>& images) {
    QList<QPair<int, QByteArray>> entries;
    for (auto it = images.cbegin(); it != images.cend(); ++it) {
        if (it.value().isNull())
            continue;
        const QImage square = it.value().width() == it.key() && it.value().height() == it.key()
                                  ? it.value() : renderSize(it.value(), it.key(), false);
        QByteArray payload;
        if (it.key() >= 256) {
            QBuffer buffer(&payload);
            buffer.open(QIODevice::WriteOnly);
            square.save(&buffer, "PNG");
        } else
            payload = bmpEntry(square);
        entries.append({it.key(), payload});
    }
    QByteArray out;
    appendLE(out, 0, 2);
    appendLE(out, 1, 2);
    appendLE(out, quint32(entries.size()), 2);
    quint32 offset = 6 + 16 * quint32(entries.size());
    for (const auto& [size, payload] : entries) {
        out.append(char(size >= 256 ? 0 : size));
        out.append(char(size >= 256 ? 0 : size));
        out.append(char(0));
        out.append(char(0));
        appendLE(out, 1, 2);
        appendLE(out, 32, 2);
        appendLE(out, quint32(payload.size()), 4);
        appendLE(out, offset, 4);
        offset += quint32(payload.size());
    }
    for (const auto& entry : entries)
        out.append(entry.second);
    return out;
}

bool writeIco(const QString& path, const QMap<int, QImage>& images, QString* error) {
    const QByteArray bytes = encodeIco(images);
    if (bytes.size() <= 6) {
        if (error) *error = "No images to write";
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}
}
