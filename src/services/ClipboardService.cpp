#include "ClipboardService.h"
#include <QGuiApplication>
#include <QClipboard>
#include <QMimeData>
#include <QUrl>
#include <QFileInfo>
#include <QFile>

namespace Services {

ClipboardService::ClipboardService() = default;

bool ClipboardService::hasImageContent() const {
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return false;

    // 1. Check direct clipboard image (handles Windows DIB/bitmap/Snipping Tool)
    if (!clipboard->image().isNull()) {
        return true;
    }

    const QMimeData* mimeData = clipboard->mimeData();
    if (!mimeData) return false;

    if (mimeData->hasImage()) {
        return true;
    }

    if (mimeData->hasUrls()) {
        const QList<QUrl> urls = mimeData->urls();
        for (const QUrl& url : urls) {
            QString localFile = url.toLocalFile();
            QString ext = QFileInfo(localFile).suffix().toLower();
            if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp" || ext == "gif" || ext == "tiff") {
                return true;
            }
        }
    }

    if (mimeData->hasText()) {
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

    // 3. Check bitmap image data (e.g. Snipping tool, PrtScn, browser copy image, Photoshop)
    if (items.empty()) {
        QImage clipImg = clipboard->image();
        if (!clipImg.isNull()) {
            ClipboardItem item;
            item.type = ClipboardItem::Type::ImageData;
            item.image = clipImg.convertToFormat(QImage::Format_RGBA8888);
            items.push_back(std::move(item));
        } else if (mimeData && mimeData->hasImage()) {
            QImage img = qvariant_cast<QImage>(mimeData->imageData());
            if (!img.isNull()) {
                ClipboardItem item;
                item.type = ClipboardItem::Type::ImageData;
                item.image = img.convertToFormat(QImage::Format_RGBA8888);
                items.push_back(std::move(item));
            }
        }
    }

    return items;
}

} // namespace Services
