// Checks the SVG -> vector PDF conversion and the clipboard formats set for design applications.
// Usage: VectorClipboardTests [file.svg]   (needs a desktop session: it uses the real Windows clipboard)
#include "services/VectorClipboard.h"
#include <QApplication>
#include <QFile>
#include <QTextStream>
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#endif

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what.toLocal8Bit().constData());
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const QString path = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString("D:/Installers/Style/Icons/Costum/Empty.svg");
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), "open " + path);
    const QByteArray svg = file.readAll();

    QSizeF size;
    QString error;
    const QByteArray pdf = Services::VectorClipboard::svgToPdf(svg, &size, &error);
    check(!pdf.isEmpty(), "svg converts to pdf " + error);
    check(pdf.startsWith("%PDF-"), "pdf header");
    check(size == QSizeF(256, 256), QString("page size %1x%2 pt").arg(size.width()).arg(size.height()));
    check(!pdf.contains("/Subtype /Image") && !pdf.contains("/Subtype/Image"), "pdf stays vector (no image object)");
    {
        QFile out("vector_test.pdf");
        if (out.open(QIODevice::WriteOnly)) out.write(pdf);
    }

    check(Services::VectorClipboard::copySvgFile(path, &error), "copySvgFile " + error);
    app.processEvents();
#ifdef _WIN32
    QStringList names;
    bool opened = false;
    for (int attempt = 0; attempt < 40 && !opened; ++attempt) { // other programs may hold the clipboard for a moment
        app.processEvents();
        Sleep(50);
        opened = OpenClipboard(nullptr);
    }
    std::printf("OpenClipboard: %s\n", opened ? "ok" : "failed");
    if (opened) {
        for (UINT format = EnumClipboardFormats(0); format; format = EnumClipboardFormats(format)) {
            wchar_t name[256] = {};
            if (GetClipboardFormatNameW(format, name, 255) > 0) names << QString::fromWCharArray(name);
            else names << QString("#%1").arg(format);
        }
        CloseClipboard();
    }
    std::printf("clipboard formats: %s\n", names.join(", ").toLocal8Bit().constData());
    for (const auto& wanted : {"Adobe Illustrator", "AICB", "Portable Document Format", "image/svg+xml"})
        check(names.contains(wanted), QString("clipboard has format ") + wanted);
    check(names.contains("#2") || names.contains("#8") || names.contains("#17") || names.contains("PNG"), "bitmap fallback present");
#endif
    return failures ? 1 : 0;
}
