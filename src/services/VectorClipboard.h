#pragma once
#include <QByteArray>
#include <QSizeF>
#include <QString>

namespace Services::VectorClipboard {
// An SVG file as vector data for design applications (Photoshop, Illustrator, Affinity ...).
// The drawing is written as a real vector PDF (paths stay paths, one SVG unit = one point) and put on the
// clipboard under the names those programs read for pasted vector art, next to the SVG source and a bitmap
// fallback, so Photoshop offers its Paste dialog (Smart Object / Shape Layer / Path / Pixels).
QByteArray svgToPdf(const QByteArray& svg, QSizeF* size = nullptr, QString* error = nullptr);
bool copySvgFile(const QString& path, QString* error = nullptr);
// Names of the clipboard formats set by copySvgFile (for tests and diagnostics).
QStringList clipboardFormatNames();
}
