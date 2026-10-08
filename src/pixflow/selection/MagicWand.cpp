#include "MagicWand.h"
#include <queue>
#include <vector>
#include <cmath>
#include <algorithm>

namespace QuickCanvas {

void MagicWand::rgbToLab(QRgb rgb, double& L, double& a, double& b) {
    // 1. sRGB to linear RGB
    auto pivot = [](double n) -> double {
        return (n > 0.04045) ? std::pow((n + 0.055) / 1.055, 2.4) : (n / 12.92);
    };

    double r = pivot(qRed(rgb) / 255.0);
    double g = pivot(qGreen(rgb) / 255.0);
    double bl = pivot(qBlue(rgb) / 255.0);

    // 2. Linear RGB to XYZ (D65 illuminant)
    double x = r * 0.4124564 + g * 0.3575761 + bl * 0.1804375;
    double y = r * 0.2126729 + g * 0.7151522 + bl * 0.0721750;
    double z = r * 0.0193339 + g * 0.1191920 + bl * 0.9503041;

    x /= 0.95047;
    y /= 1.00000;
    z /= 1.08883;

    // 3. XYZ to CIELab
    auto f = [](double t) -> double {
        return (t > 0.008856) ? std::cbrt(t) : (7.787 * t + 16.0 / 116.0);
    };

    double fx = f(x);
    double fy = f(y);
    double fz = f(z);

    L = (116.0 * fy) - 16.0;
    a = 500.0 * (fx - fy);
    b = 200.0 * (fy - fz);
}

double MagicWand::colorDistance(QRgb c1, QRgb c2) {
    // Alpha check: if one is completely transparent and other is not, distance is high
    int a1 = qAlpha(c1);
    int a2 = qAlpha(c2);
    if (a1 < 10 && a2 < 10) return 0.0;
    if ((a1 < 10) != (a2 < 10)) return 100.0;

    double L1, a_1, b1;
    double L2, a_2, b2;
    rgbToLab(c1, L1, a_1, b1);
    rgbToLab(c2, L2, a_2, b2);

    double dL = L1 - L2;
    double da = a_1 - a_2;
    double db = b1 - b2;
    double alphaDiff = (std::abs(a1 - a2) / 255.0) * 50.0;

    return std::sqrt(dL * dL + da * da + db * db) + alphaDiff;
}

QImage MagicWand::createSelection(const QImage& sourceImage, const QPoint& seedPoint, const MagicWandOptions& options) {
    if (sourceImage.isNull() || !sourceImage.rect().contains(seedPoint)) {
        return QImage();
    }

    int width = sourceImage.width();
    int height = sourceImage.height();
    QImage mask(width, height, QImage::Format_Grayscale8);
    mask.fill(0);

    QImage src = sourceImage.format() == QImage::Format_ARGB32_Premultiplied ? sourceImage : sourceImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QRgb targetColor = src.pixel(seedPoint);

    // Tolerance threshold mapped to CIELab distance (0..100)
    double threshold = (options.tolerance / 255.0) * 75.0;

    if (!options.contiguous) {
        // Global color selection
        for (int y = 0; y < height; ++y) {
            const QRgb* srcLine = reinterpret_cast<const QRgb*>(src.constScanLine(y));
            uchar* maskLine = mask.scanLine(y);
            for (int x = 0; x < width; ++x) {
                double dist = colorDistance(srcLine[x], targetColor);
                if (dist <= threshold) {
                    maskLine[x] = 255;
                }
            }
        }
    } else {
        // Queue-based BFS Flood Fill
        std::vector<bool> visited(width * height, false);
        std::queue<QPoint> queue;

        queue.push(seedPoint);
        visited[seedPoint.y() * width + seedPoint.x()] = true;
        mask.scanLine(seedPoint.y())[seedPoint.x()] = 255;

        const int dx[] = { 0, 0, 1, -1 };
        const int dy[] = { 1, -1, 0, 0 };

        while (!queue.empty()) {
            QPoint pt = queue.front();
            queue.pop();

            for (int i = 0; i < 4; ++i) {
                int nx = pt.x() + dx[i];
                int ny = pt.y() + dy[i];

                if (nx >= 0 && nx < width && ny >= 0 && ny < height) {
                    int idx = ny * width + nx;
                    if (!visited[idx]) {
                        visited[idx] = true;
                        QRgb currentColor = src.pixel(nx, ny);
                        double dist = colorDistance(currentColor, targetColor);

                        if (dist <= threshold) {
                            mask.scanLine(ny)[nx] = 255;
                            queue.push(QPoint(nx, ny));
                        }
                    }
                }
            }
        }
    }

    // Optional Anti-Aliasing on selection edges
    if (options.antialiasing) {
        QImage smoothed = mask.copy();
        for (int y = 1; y < height - 1; ++y) {
            uchar* lineDst = mask.scanLine(y);
            for (int x = 1; x < width - 1; ++x) {
                if (lineDst[x] == 255) {
                    // Check if adjacent to boundary
                    bool nearEdge = (smoothed.constScanLine(y - 1)[x] == 0) ||
                                    (smoothed.constScanLine(y + 1)[x] == 0) ||
                                    (smoothed.constScanLine(y)[x - 1] == 0) ||
                                    (smoothed.constScanLine(y)[x + 1] == 0);
                    if (nearEdge) {
                        int avg = (smoothed.constScanLine(y - 1)[x] +
                                   smoothed.constScanLine(y + 1)[x] +
                                   smoothed.constScanLine(y)[x - 1] +
                                   smoothed.constScanLine(y)[x + 1] +
                                   lineDst[x] * 4) / 8;
                        lineDst[x] = static_cast<uchar>(avg);
                    }
                }
            }
        }
    }

    return mask;
}

} // namespace QuickCanvas
