// Reduces an image to a small icon size with the pixel-art reducer and writes a magnified PNG per setting.
// Usage: IconReduceTool <source.png|draw> <size> <outDir> [#mainColor]
// With "draw" a clipboard-like test icon with gradients and soft edges is generated.
#include "core/icon/IconEncoder.h"
#include <QDir>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <cstdio>

static QImage drawTestIcon() {
    QImage image(512, 512, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#07111c"));
    p.drawRoundedRect(QRectF(8, 8, 496, 496), 110, 110);
    QLinearGradient grad(0, 100, 512, 440);
    grad.setColorAt(0, QColor("#00e5ff"));
    grad.setColorAt(1, QColor("#0a6cff"));
    p.setPen(QPen(QBrush(grad), 40, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(150, 130, 212, 280), 36, 36);
    p.setPen(Qt::NoPen);
    p.setBrush(grad);
    p.drawRoundedRect(QRectF(190, 80, 132, 80), 28, 28);
    p.setBrush(QColor("#07111c"));
    p.drawEllipse(QPointF(256, 100), 16, 16);
    QLinearGradient bars(190, 0, 330, 0);
    bars.setColorAt(0, QColor("#bff0ff"));
    bars.setColorAt(1, QColor("#2a8bff"));
    p.setBrush(bars);
    for (int i = 0; i < 3; ++i)
        p.drawRoundedRect(QRectF(190, 220 + i * 52, i == 1 ? 110 : 130, 28), 14, 14);
    return image;
}

static QImage magnify(const QImage& icon, int zoom) {
    QImage out(icon.width() * zoom, icon.height() * zoom, QImage::Format_ARGB32_Premultiplied);
    out.fill(QColor("#1b2433"));
    QPainter p(&out);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#273245"));
    for (int y = 0; y < out.height(); y += 8)
        for (int x = 0; x < out.width(); x += 8)
            if (((x + y) / 8) % 2 == 0) p.drawRect(x, y, 8, 8);
    p.drawImage(out.rect(), icon.scaled(out.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation));
    return out;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (argc < 4) { std::puts("usage: IconReduceTool <source.png|draw> <size> <outDir> [#mainColor]"); return 2; }
    const QString src = QString::fromLocal8Bit(argv[1]);
    const int size = QString(argv[2]).toInt();
    const QString dir = QString::fromLocal8Bit(argv[3]);
    QDir().mkpath(dir);
    const QImage source = src == "draw" ? drawTestIcon() : QImage(src);
    if (source.isNull()) { std::puts("cannot read source"); return 1; }
    source.save(QDir(dir).filePath("source.png"));
    const QColor main = argc > 4 ? QColor(QString::fromLocal8Bit(argv[4])) : QColor("#00b4ff");
    struct Case { const char* name; Core::Icon::ReduceOptions options; bool pixel; };
    Core::Icon::ReduceOptions plain; plain.smoothing = 0; plain.priority = 0;
    Core::Icon::ReduceOptions smooth = plain; smooth.smoothing = 2;
    Core::Icon::ReduceOptions withMain = smooth; withMain.mainColor = main; withMain.priority = 70;
    Core::Icon::ReduceOptions strict = withMain; strict.threshold = 70;
    Core::Icon::ReduceOptions cut; cut.smart = false; cut.alphaCut = true; cut.threshold = 50;
    const Case cases[] = {{"smooth_old", plain, false}, {"pixel_plain", plain, true}, {"pixel_smooth2", smooth, true},
                          {"pixel_main", withMain, true}, {"pixel_main_thr70", strict, true},
                          {"plain_alpha_cut50", cut, true}};
    for (const auto& c : cases) {
        const QImage icon = Core::Icon::renderSize(source, size, c.pixel, c.options);
        magnify(icon, 512 / size).save(QDir(dir).filePath(QString("%1.png").arg(c.name)));
        if (c.pixel && c.options.mainColor.isValid())
            magnify(Core::Icon::smoothResult(icon, 45), 512 / size).save(QDir(dir).filePath(QString("%1_aa45.png").arg(c.name)));
        std::printf("%s %s\n", c.name, c.options.key().toLocal8Bit().constData());
    }
    return 0;
}
