#include "ClipboardService.h"
#include <QGuiApplication>
#include <QClipboard>
#include <QMimeData>
#include <QUrl>
#include <QFileInfo>
#include <QFile>
#include <QPixmap>

namespace Services {

ClipboardService::ClipboardService() = default;

static QImage extractImageFromClipboardHelper(const QClipboard* clipboard, const QMimeData* mimeData) {
    if (!clipboard) return {};

    // 1. Direct QClipboard::image()
    QImage img = clipboard->image();
    if (!img.isNull()) return img;

    // 2. Direct QClipboard::pixmap()
    QPixmap pm = clipboard->pixmap();
    if (!pm.isNull()) return pm.toImage();

    if (!mimeData) return {};

    // 3. QMimeData::imageData()
    if (mimeData->hasImage()) {
        QVariant v = mimeData->imageData();
        if (v.canConvert<QImage>()) {
            QImage vi = v.value<QImage>();
            if (!vi.isNull()) return vi;
        }
        if (v.canConvert<QPixmap>()) {
            QPixmap vp = v.value<QPixmap>();
            if (!vp.isNull()) return vp.toImage();
        }
    }

    // 4. Raw format bytes: image/png, PNG, image/bmp, DeviceIndependentBitmap
    const char* formats[] = { "image/png", "PNG", "image/bmp", "image/x-bmp", "image/jpeg", "image/webp", "DeviceIndependentBitmap" };
    for (const char* fmt : formats) {
        if (mimeData->hasFormat(fmt)) {
            QByteArray raw = mimeData->data(fmt);
            if (!raw.isEmpty()) {
                QImage loadedImg;
                if (loadedImg.loadFromData(raw)) {
                    return loadedImg;
                }
            }
        }
    }

    return {};
}

bool ClipboardService::hasImageContent() const {
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return false;

    const QMimeData* mimeData = clipboard->mimeData();

    QImage testImg = extractImageFromClipboardHelper(clipboard, mimeData);
    if (!testImg.isNull()) {
        return true;
    }

    if (mimeData && mimeData->hasUrls()) {
        const QList<QUrl> urls = mimeData->urls();
        for (const QUrl& url : urls) {
            QString localFile = url.toLocalFile();
            QString ext = QFileInfo(localFile).suffix().toLower();
            if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp" || ext == "gif" || ext == "tiff") {
                return true;
            }
        }
    }

    if (mimeData && mimeData->hasText()) {
        QString txt = mimeData->text().trimmed();
        if (txt.startsWith("file:///", Qt::CaseInsensitive)) {
            txt = QUrl(txt).toLocalFile();
        }
        if (QFile::exists(txt)) {
            QString ext = QFileInfo(txt).suffix().toLower();
            if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp" || ext == "gif" || ext == "tiff") {
                return true;
            }
        }
    }

    return false;
}

std::vector<ClipboardItem> ClipboardService::extractClipboardItems() const {
    std::vector<ClipboardItem> items;
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return items;

    const QMimeData* mimeData = clipboard->mimeData();

    // 1. Check if files are copied via URLs
    if (mimeData && mimeData->hasUrls()) {
        const QList<QUrl> urls = mimeData->urls();
        for (const QUrl& url : urls) {
            QString localFile = url.toLocalFile();
            QString ext = QFileInfo(localFile).suffix().toLower();
            if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp" || ext == "gif" || ext == "tiff") {
                ClipboardItem item;
                item.type = ClipboardItem::Type::FilePath;
                item.filePath = localFile.toStdString();
                items.push_back(std::move(item));
            }
        }
    }

    // 2. Check if clipboard text is a local image file path
    if (items.empty() && mimeData && mimeData->hasText()) {
        QString txt = mimeData->text().trimmed();
        if (txt.startsWith("file:///", Qt::CaseInsensitive)) {
            txt = QUrl(txt).toLocalFile();
        }
        if (QFile::exists(txt)) {
            QString ext = QFileInfo(txt).suffix().toLower();
            if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp" || ext == "gif" || ext == "tiff") {
                ClipboardItem item;
                item.type = ClipboardItem::Type::FilePath;
                item.filePath = txt.toStdString();
                items.push_back(std::move(item));
            }
        }
    }

    // 3. Check bitmap image data (e.g. Snipping tool, PrtScn, browser copy image, Photoshop, etc.)
    if (items.empty()) {
        QImage clipImg = extractImageFromClipboardHelper(clipboard, mimeData);
        if (!clipImg.isNull()) {
            ClipboardItem item;
            item.type = ClipboardItem::Type::ImageData;
            item.image = clipImg.convertToFormat(QImage::Format_RGBA8888);
            items.push_back(std::move(item));
        }
    }

    return items;
}

} // namespace Services
