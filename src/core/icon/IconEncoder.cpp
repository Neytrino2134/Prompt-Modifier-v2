#include "IconEncoder.h"
#include <QBuffer>
#include <QHash>
#include <cmath>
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

// Pixel-art reduction: every target pixel looks at its block of source pixels and takes
// a real colour from it (the dominant cluster, biased towards colours that stand out
// from the block average so thin strokes survive) instead of blending. Alpha is binary.
double colorDistance(double r1, double g1, double b1, double r2, double g2, double b2) {
    return std::sqrt((r1 - r2) * (r1 - r2) + (g1 - g2) * (g1 - g2) + (b1 - b2) * (b1 - b2));
}

// Removes one-pixel bumps and dents on straight edges and stray colour outliers (level >= 2).
// One-pixel lines and gaps are kept: a bump needs a supporting edge at least three pixels wide.
void smoothPixels(QImage& image, int level) {
    const int w = image.width(), h = image.height();
    for (int pass = 0; pass < level; ++pass) {
        const QImage src = image;
        const auto px = [&](int x, int y) -> QRgb {
            if (x < 0 || y < 0 || x >= w || y >= h) return 0;
            return reinterpret_cast<const QRgb*>(src.constScanLine(y))[x];
        };
        const auto on = [&](int x, int y) { return qAlpha(px(x, y)) >= 128; };
        for (int y = 0; y < h; ++y) {
            auto* dst = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < w; ++x) {
                const int dxs[4] = {0, 0, 1, -1}, dys[4] = {-1, 1, 0, 0};
                QRgb adj[4];
                int count = 0, side = -1;
                for (int k = 0; k < 4; ++k)
                    if (on(x + dxs[k], y + dys[k])) { adj[count++] = px(x + dxs[k], y + dys[k]); side = k; }
                if (!on(x, y)) {
                    if (count >= 3) {   // dent: fill with the neighbours' average
                        int r = 0, g = 0, b = 0;
                        for (int k = 0; k < count; ++k) { r += qRed(adj[k]); g += qGreen(adj[k]); b += qBlue(adj[k]); }
                        dst[x] = qRgba(r / count, g / count, b / count, 255);
                    }
                    continue;
                }
                if (count == 1) {       // bump: the supporting neighbour has opaque pixels on both sides of it
                    const int sx = x + dxs[side], sy = y + dys[side];
                    const bool wide = dxs[side] == 0 ? on(sx - 1, sy) && on(sx + 1, sy) : on(sx, sy - 1) && on(sx, sy + 1);
                    if (wide) { dst[x] = 0; continue; }
                }
                if (level >= 2 && count >= 3) {   // colour outlier among three similar neighbours
                    double bestMean[3] = {0, 0, 0};
                    int bestGroup = 0;
                    for (int i = 0; i < count; ++i) {
                        double r = 0, g = 0, b = 0;
                        int group = 0;
                        for (int j = 0; j < count; ++j)
                            if (colorDistance(qRed(adj[i]), qGreen(adj[i]), qBlue(adj[i]), qRed(adj[j]), qGreen(adj[j]), qBlue(adj[j])) < 40) {
                                r += qRed(adj[j]); g += qGreen(adj[j]); b += qBlue(adj[j]); ++group;
                            }
                        if (group > bestGroup) { bestGroup = group; bestMean[0] = r / group; bestMean[1] = g / group; bestMean[2] = b / group; }
                    }
                    const QRgb self = px(x, y);
                    if (bestGroup >= 3 && colorDistance(qRed(self), qGreen(self), qBlue(self), bestMean[0], bestMean[1], bestMean[2]) > 60)
                        dst[x] = qRgba(int(bestMean[0] + 0.5), int(bestMean[1] + 0.5), int(bestMean[2] + 0.5), 255);
                }
            }
        }
    }
}

QImage pixelReduce(const QImage& source, int width, int height, const ReduceOptions& options) {
    const double coverage = options.alphaCut ? std::clamp(options.threshold, 1, 100) / 100.0 : 0.5;
    const bool hasMain = options.mainColor.isValid();
    const double mainWeight = std::clamp(options.priority, 0, 100) / 100.0 * 6.0;
    const QImage src = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImage out(width, height, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const double sx = double(src.width()) / width, sy = double(src.height()) / height;
    struct Bucket { double r = 0, g = 0, b = 0, w = 0; };
    for (int dy = 0; dy < height; ++dy) {
        const int y0 = int(std::floor(dy * sy)), y1 = std::min(src.height(), std::max(y0 + 1, int(std::ceil((dy + 1) * sy))));
        auto* dst = reinterpret_cast<QRgb*>(out.scanLine(dy));
        for (int dx = 0; dx < width; ++dx) {
            const int x0 = int(std::floor(dx * sx)), x1 = std::min(src.width(), std::max(x0 + 1, int(std::ceil((dx + 1) * sx))));
            const int total = (x1 - x0) * (y1 - y0);
            double alphaSum = 0, mr = 0, mg = 0, mb = 0, mw = 0;
            QHash<int, Bucket> buckets;
            for (int y = y0; y < y1; ++y) {
                const auto* line = reinterpret_cast<const QRgb*>(src.constScanLine(y));
                for (int x = x0; x < x1; ++x) {
                    const int a = qAlpha(line[x]);
                    alphaSum += a;
                    if (a < 128) continue;
                    const QRgb p = qUnpremultiply(line[x]);
                    const double w = a / 255.0;
                    mr += qRed(p) * w; mg += qGreen(p) * w; mb += qBlue(p) * w; mw += w;
                    Bucket& bucket = buckets[(qRed(p) >> 4) << 8 | (qGreen(p) >> 4) << 4 | (qBlue(p) >> 4)];
                    bucket.r += qRed(p) * w; bucket.g += qGreen(p) * w; bucket.b += qBlue(p) * w; bucket.w += w;
                }
            }
            if (mw <= 0 || alphaSum < coverage * 255.0 * total) continue; // not filled enough: stays transparent
            mr /= mw; mg /= mw; mb /= mw;
            double best = -1, br = 0, bg = 0, bb = 0;
            for (const Bucket& bucket : std::as_const(buckets)) {
                const double r = bucket.r / bucket.w, g = bucket.g / bucket.w, b = bucket.b / bucket.w;
                const double dist = std::sqrt((r - mr) * (r - mr) + (g - mg) * (g - mg) + (b - mb) * (b - mb)) / 441.0;
                double score = bucket.w * (1.0 + 2.0 * dist);
                if (hasMain) {   // colours adj the chosen main colour get priority
                    const double adj = std::max(0.0, 1.0 - colorDistance(r, g, b, options.mainColor.red(), options.mainColor.green(), options.mainColor.blue()) / 110.0);
                    score *= 1.0 + mainWeight * adj;
                }
                if (score > best) { best = score; br = r; bg = g; bb = b; }
            }
            // Average the pixels close to the winner so gradients inside a stroke stay clean.
            double sr = 0, sg = 0, sb = 0, sw = 0;
            for (int y = y0; y < y1; ++y) {
                const auto* line = reinterpret_cast<const QRgb*>(src.constScanLine(y));
                for (int x = x0; x < x1; ++x) {
                    const int a = qAlpha(line[x]);
                    if (a < 128) continue;
                    const QRgb p = qUnpremultiply(line[x]);
                    const double d = std::sqrt((qRed(p) - br) * (qRed(p) - br) + (qGreen(p) - bg) * (qGreen(p) - bg) + (qBlue(p) - bb) * (qBlue(p) - bb));
                    if (d > 48) continue;
                    sr += qRed(p); sg += qGreen(p); sb += qBlue(p); sw += 1;
                }
            }
            if (sw > 0) { br = sr / sw; bg = sg / sw; bb = sb / sw; }
            dst[dx] = qRgba(int(br + 0.5), int(bg + 0.5), int(bb + 0.5), 255);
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

QImage renderSize(const QImage& source, int size, bool sharpen, const ReduceOptions& options) {
    QImage canvas(size, size, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    if (source.isNull())
        return canvas;
    QImage current = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int longSide = std::max(current.width(), current.height());
    const bool smart = sharpen && options.smart && size <= 128 && longSide > size;
    if (smart) {
        const double fit = double(size) / longSide;
        current = pixelReduce(current, std::max(1, int(std::lround(current.width() * fit))),
                              std::max(1, int(std::lround(current.height() * fit))), options);
        if (options.smoothing > 0) smoothPixels(current, std::min(options.smoothing, 3));
    } else if (longSide != size) {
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
    if (sharpen && size <= 48 && longSide < size)
        canvas = unsharp(canvas, size <= 32 ? 0.45f : 0.3f);
    QImage result = canvas.convertToFormat(QImage::Format_ARGB32);
    if (options.alphaCut) {   // transparency threshold: every pixel becomes fully opaque or fully transparent
        const int limit = std::clamp(int(std::lround(std::clamp(options.threshold, 1, 100) * 2.55)), 1, 255);
        for (int y = 0; y < result.height(); ++y) {
            auto* line = reinterpret_cast<QRgb*>(result.scanLine(y));
            for (int x = 0; x < result.width(); ++x)
                line[x] = qAlpha(line[x]) >= limit ? (line[x] | 0xff000000u) : 0u;
        }
    }
    return result;
}

QImage smoothResult(const QImage& image, int strength) {
    if (image.isNull() || strength <= 0) return image;
    const double mix = std::clamp(strength, 1, 100) / 100.0;
    const QImage src = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImage out = src;
    const int w = src.width(), h = src.height();
    static const int kernel[3] = {1, 2, 1};
    for (int y = 0; y < h; ++y) {
        auto* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        const auto* mid = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            double acc[4] = {0, 0, 0, 0}, total = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int xx = std::clamp(x + dx, 0, w - 1), yy = std::clamp(y + dy, 0, h - 1);
                    const QRgb p = reinterpret_cast<const QRgb*>(src.constScanLine(yy))[xx];
                    const double weight = kernel[dx + 1] * kernel[dy + 1];
                    acc[0] += qAlpha(p) * weight; acc[1] += qRed(p) * weight; acc[2] += qGreen(p) * weight; acc[3] += qBlue(p) * weight;
                    total += weight;
                }
            const QRgb p = mid[x];
            const int a = int(qAlpha(p) + (acc[0] / total - qAlpha(p)) * mix + 0.5);
            const auto channel = [&](int original, double sum) {
                return std::clamp(int(original + (sum / total - original) * mix + 0.5), 0, a);
            };
            dst[x] = qRgba(channel(qRed(p), acc[1]), channel(qGreen(p), acc[2]), channel(qBlue(p), acc[3]), a);
        }
    }
    return out.convertToFormat(QImage::Format_ARGB32);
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
