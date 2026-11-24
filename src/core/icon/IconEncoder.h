#pragma once
#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QMap>
#include <QString>
#include <QVector>

namespace Core::Icon {
// Sizes written to every icon: Explorer, taskbar, title bars and high-DPI scaling.
inline const QVector<int> Sizes{16, 24, 32, 48, 64, 128, 256};

// Tuning of the pixel-art reduction used for sizes up to 128 px.
struct ReduceOptions {
    QColor mainColor;     // invalid = none: the icon's main colour, preferred when a block holds several colours
    int priority = 60;    // 0-100: how strongly the main colour wins
    int threshold = 50;   // 1-100 %: how filled a pixel must be to stay opaque (used when alphaCut is on)
    bool alphaCut = false; // transparency threshold on/off, independent of the smart conversion
    bool smart = true;     // smart (pixel-art) conversion on/off for this size
    int smoothing = 1;    // 0-3: removes bumps, dents and stray pixels on flat areas
    QString key() const {
        return QString("%1/%2/%3/%4/%5/%6").arg(mainColor.isValid() ? mainColor.name() : QString("-")).arg(priority).arg(threshold).arg(smoothing).arg(alphaCut ? 1 : 0).arg(smart ? 1 : 0);
    }
    bool operator==(const ReduceOptions& o) const { return key() == o.key(); }
};

// Fits `source` into a transparent size x size square. Large reductions are done in
// halving steps so small sizes keep detail; `sharpen` makes sizes up to 128 px use the
// pixel-art reduction (real block colours, binary alpha) tuned by `options`.
QImage renderSize(const QImage& source, int size, bool sharpen, const ReduceOptions& options = ReduceOptions());

// Light anti-aliasing for finished pixel icons: blends every pixel towards a 3x3 weighted average
// (premultiplied, so transparent edges soften too). `strength` 1-100; stair steps get less jagged.
QImage smoothResult(const QImage& image, int strength);

// Writes one directory entry per image: 32-bit BMP data below 256 px (accepted by
// every Windows loader and the resource compiler) and PNG data at 256 px.
QByteArray encodeIco(const QMap<int, QImage>& images);
bool writeIco(const QString& path, const QMap<int, QImage>& images, QString* error);
}
