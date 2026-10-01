#include "ClipboardService.h"
#include <QGuiApplication>
#include <QMimeData>
#include <QUrl>
#include <QFileInfo>

namespace Services {

ClipboardService::ClipboardService() = default;

bool ClipboardService::hasImageContent() const {
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return false;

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

    return false;
}

std::vector<ClipboardItem> ClipboardService::extractClipboardItems() const {
    std::vector<ClipboardItem> items;
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) return items;

    const QMimeData* mimeData = clipboard->mimeData();
    if (!mimeData) return items;

    // 1. Check if files are copied
    if (mimeData->hasUrls()) {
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

    // 2. If no files, check bitmap image data (e.g. Snipping tool, browser copy image)
    if (items.empty() && mimeData->hasImage()) {
        QImage img = qvariant_cast<QImage>(mimeData->imageData());
        if (!img.isNull()) {
            ClipboardItem item;
            item.type = ClipboardItem::Type::ImageData;
            item.image = img.convertToFormat(QImage::Format_RGBA8888);
            items.push_back(std::move(item));
        }
    }

    return items;
}

} // namespace Services
