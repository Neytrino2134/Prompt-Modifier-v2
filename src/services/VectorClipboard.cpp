#include "VectorClipboard.h"
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QFile>
#include <QImage>
#include <QMimeData>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSvgRenderer>
#include <algorithm>

namespace Services::VectorClipboard {
namespace {
// Windows clipboard formats are addressed through this mime type form: Qt registers the named format.
QString windowsFormat(const QString& name) {
    return QString("application/x-qt-windows-mime;value=\"%1\"").arg(name);
}
}

QStringList clipboardFormatNames() {
    // "Adobe Illustrator" / "AICB" are the Illustrator clipboard formats, "Portable Document Format" the PDF one.
    return {"Adobe Illustrator", "AICB", "Portable Document Format", "application/pdf", "image/svg+xml"};
}

QByteArray svgToPdf(const QByteArray& svg, QSizeF* size, QString* error) {
    QSvgRenderer renderer(svg);
    if (!renderer.isValid()) {
        if (error) *error = "The file is not a readable SVG";
        return {};
    }
    QSizeF pageSize = renderer.viewBoxF().size();
    if (pageSize.isEmpty()) pageSize = QSizeF(renderer.defaultSize());
    if (pageSize.isEmpty()) {
        if (error) *error = "The SVG has no size";
        return {};
    }
    QByteArray pdf;
    QBuffer buffer(&pdf);
    buffer.open(QIODevice::WriteOnly);
    QPdfWriter writer(&buffer);
    writer.setResolution(72); // one painter unit = one point, so SVG units map 1:1 to artboard points
    writer.setPageSize(QPageSize(pageSize, QPageSize::Point));
    writer.setPageMargins(QMarginsF(0, 0, 0, 0));
    writer.setCreator("Prompt Modifier 2");
    writer.setTitle("SVG vector");
    QPainter painter(&writer);
    if (!painter.isActive()) {
        if (error) *error = "Cannot write the vector data";
        return {};
    }
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, QRectF(QPointF(0, 0), pageSize));
    painter.end();
    if (size) *size = pageSize;
    return pdf;
}

bool copySvgFile(const QString& path, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = "Cannot read " + path;
        return false;
    }
    const QByteArray svg = file.readAll();
    QSizeF size;
    const QByteArray pdf = svgToPdf(svg, &size, error);
    if (pdf.isEmpty()) return false;

    auto* mime = new QMimeData;
    mime->setData("image/svg+xml", svg);
    mime->setData("application/pdf", pdf);
    for (const auto& name : {"Adobe Illustrator", "AICB", "Portable Document Format"})
        mime->setData(windowsFormat(name), pdf);
    // Bitmap fallback for programs that read neither vector format.
    QSvgRenderer renderer(svg);
    const double scale = std::max(1.0, 1024.0 / std::max(size.width(), size.height()));
    QImage image(QSize(int(size.width() * scale), int(size.height() * scale)), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        renderer.render(&painter);
    }
    mime->setImageData(image);
    QApplication::clipboard()->setMimeData(mime);
    return true;
}
}
