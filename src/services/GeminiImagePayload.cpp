#include "GeminiClient.h"
#include "ImageExecutionService.h"
#include "LogService.h"
#include "ImageProcessing.h"
#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QImage>
#include <QBuffer>
#include <QUrlQuery>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

namespace Services {

QString GeminiClient::imageToBase64(const QString &path, QString *outMimeType) const {
    if (path.isEmpty() || !QFile::exists(path))
        return "";
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return "";
    QByteArray data = f.readAll();
    f.close();

    if (outMimeType) {
        QString ext = QFileInfo(path).suffix().toLower();
        if (ext == "jpg" || ext == "jpeg")
            *outMimeType = "image/jpeg";
        else if (ext == "webp")
            *outMimeType = "image/webp";
        else if (ext == "bmp")
            *outMimeType = "image/bmp";
        else
            *outMimeType = "image/png";
    }

    return QString::fromLatin1(data.toBase64());
}

QJsonObject GeminiClient::buildImagePayload(const ImageRequest &r, QString *error) {
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return QJsonObject{};
    };
    if (error)
        error->clear();
    if (r.prompt.trimmed().isEmpty())
        return fail("Image prompt cannot be empty.");
    if (r.images.size() > 14)
        return fail("Too many reference images (maximum 14).");
    QJsonArray parts;
    QSize primarySize;
    auto appendImage = [&parts, &r, &primarySize](const QString &path, bool mask = false) {
        QImage image(path);
        if (image.isNull())
            return false;
        if (mask && image.size() != primarySize)
            return false;
        if (!mask && primarySize.isEmpty())
            primarySize = image.size();
        if (r.fitImages)
            image = ImageProcessing::fitAspect(image, r.aspectRatio, mask);
        if (image.isNull())
            return false;
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        if (!image.save(&buffer, "PNG"))
            return false;
        parts.append(
            QJsonObject{{"inlineData", QJsonObject{{"mimeType", "image/png"},
                                                   {"data", QString::fromLatin1(bytes.toBase64())}}}});
        return true;
    };
    for (const auto &path : r.images)
        if (!appendImage(path))
            return fail("Cannot decode reference image: " + path);
    QString prompt = r.prompt;
    if (!r.maskPath.isEmpty()) {
        if (r.images.isEmpty())
            return fail("A mask requires a source image.");
        parts.append(QJsonObject{{"text", "The next image is an edit selection mask, not a style reference. "
                                          "White marks the editable region; black marks areas to preserve. "
                                          "Apply the requested change only inside the white region."}});
        if (!appendImage(r.maskPath, true))
            return fail("Mask must be readable and match source image dimensions: " + r.maskPath);
    }
    if (r.outpaint) {
        if (r.outpaintPrompt.isEmpty())
            prompt += " Expand the canvas seamlessly preserving the original subject and lighting.";
        else {
            prompt = r.outpaintPrompt;
            prompt.replace("{main_prompt}", r.prompt);
        }
    }
    parts.append(QJsonObject{{"text", prompt}});
    QJsonObject config{{"responseModalities", QJsonArray{"TEXT", "IMAGE"}}};
    QJsonObject imageConfig;
    if (!r.aspectRatio.isEmpty() && r.aspectRatio != "Auto" && r.aspectRatio != "auto")
        imageConfig["aspectRatio"] = r.aspectRatio;
    // Flash 2.5 supports aspect ratio, but not configurable imageSize.
    if (!r.resolution.isEmpty() && !r.model.contains("2.5-flash-image"))
        imageConfig["imageSize"] = r.resolution;
    if (!imageConfig.isEmpty())
        config["imageConfig"] = imageConfig;
    // Nano Banana 2.1: configurable thinking level (minimal / medium / high; medium is the API default).
    const auto thinkingLevel = r.providerOptions.value("thinkingLevel").toString();
    if (!thinkingLevel.isEmpty())
        config["thinkingConfig"] = QJsonObject{{"thinkingLevel", thinkingLevel}};
    QJsonObject payload{{"contents", QJsonArray{QJsonObject{{"role", "user"}, {"parts", parts}}}},
                        {"generationConfig", config}};
    // Grounding with Google Search.
    if (r.providerOptions.value("webSearch").toString() == "1")
        payload["tools"] = QJsonArray{QJsonObject{{"google_search", QJsonObject{}}}};
    return payload;
}

} // namespace Services
