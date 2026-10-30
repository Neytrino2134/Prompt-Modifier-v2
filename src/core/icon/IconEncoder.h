#pragma once
#include <QByteArray>
#include <QImage>
#include <QMap>
#include <QString>
#include <QVector>

namespace Core::Icon {
// Sizes written to every icon: Explorer, taskbar, title bars and high-DPI scaling.
inline const QVector<int> Sizes{16, 24, 32, 48, 64, 128, 256};

// Fits `source` into a transparent size x size square. Large reductions are done in
// halving steps so small sizes keep detail; `sharpen` adds a light unsharp mask for
// sizes up to 48 px, where plain resampling looks soft.
QImage renderSize(const QImage& source, int size, bool sharpen);

// Writes one directory entry per image: 32-bit BMP data below 256 px (accepted by
// every Windows loader and the resource compiler) and PNG data at 256 px.
QByteArray encodeIco(const QMap<int, QImage>& images);
bool writeIco(const QString& path, const QMap<int, QImage>& images, QString* error);
}
