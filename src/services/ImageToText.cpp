#include "ImageToText.h"
#include "GeminiClient.h"
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QUuid>

namespace Services::ImageToText {
namespace {
const char* Instruction =
    "Extract all text visible in this image exactly as written. Keep the original language, spelling, "
    "line breaks and reading order. Output only the extracted text, without commentary, quotes, "
    "markdown or a description of the picture. If the image contains no text, reply with an empty line.";
}

void recognize(const QString& imagePath, Done done) {
    GeminiClient::instance().analyzeImage(imagePath, QString::fromLatin1(Instruction),
                                          [done = std::move(done)](bool success, const QString& result) {
        if (!done)
            return;
        if (!success)
            return done(false, result);
        const QString text = result.trimmed();
        done(!text.isEmpty(), text.isEmpty() ? QStringLiteral("No text found in the image") : text);
    });
}

void recognize(const QImage& image, Done done) {
    const QString path = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                             .filePath("pm2_ocr_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png");
    if (image.isNull() || !image.save(path, "PNG")) {
        if (done)
            done(false, QStringLiteral("Cannot prepare the image"));
        return;
    }
    recognize(path, [path, done = std::move(done)](bool ok, const QString& text) {
        QFile::remove(path);
        if (done)
            done(ok, text);
    });
}
}
