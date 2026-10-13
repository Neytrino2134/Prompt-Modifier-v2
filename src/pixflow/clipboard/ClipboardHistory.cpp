#include "ClipboardHistory.h"
#include "ClipboardManager.h"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QBuffer>
#include <QPainter>
#include <QRegularExpression>
#include <QGuiApplication>
#include <QClipboard>
#include <QMimeData>
#include <QUrl>
#include <algorithm>

namespace QuickCanvas {

ClipboardHistory &ClipboardHistory::instance() {
    static ClipboardHistory s_instance;
    return s_instance;
}

ClipboardHistory::ClipboardHistory() {
    QString appData = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (appData.isEmpty()) {
        appData = QDir::homePath() + "/AppData/Local/PixFlow";
    }
    m_storageDir = appData + "/Clipboard";
    QDir().mkpath(m_storageDir);
}

void ClipboardHistory::initialize() {
    if (property("initialized").toBool())
        return;
    setProperty("initialized", true);
    loadFromDisk();

    auto clipboard = QGuiApplication::clipboard();
    if (clipboard) {
        connect(clipboard, &QClipboard::dataChanged, this, &ClipboardHistory::onClipboardChanged,
                Qt::UniqueConnection);
    }
}

void ClipboardHistory::onClipboardChanged() {
    auto clipboard = QGuiApplication::clipboard();
    if (!clipboard)
        return;

    const QMimeData *mime = clipboard->mimeData();
    if (!mime)
        return;

    // Check for images
    if (mime->hasImage()) {
        QImage img = qvariant_cast<QImage>(mime->imageData());
        if (!img.isNull()) {
            addItem(img, false);
            return;
        }
    }

    // Check for URL / text / colors / files
    if (mime->hasUrls()) {
        QList<QUrl> urls = mime->urls();
        for (const auto &url : urls) {
            if (url.isLocalFile()) {
                addFileItem(url.toLocalFile());
            } else {
                addTextItem(url.toString());
            }
        }
        return;
    }

    if (mime->hasText()) {
        QString text = mime->text().trimmed();
        if (!text.isEmpty()) {
            addTextItem(text);
        }
    }
}

ClipboardItem ClipboardHistory::getItem(const QUuid &id) const {
    for (const auto &item : m_items) {
        if (item.id == id)
            return item;
    }
    return ClipboardItem{};
}

std::vector<ClipboardItem> ClipboardHistory::getFilteredItems(ClipboardCategory category,
                                                              const QString &searchQuery,
                                                              SortOrder sortOrder) const {
    std::vector<ClipboardItem> result;
    QString query = searchQuery.trimmed().toLower();

    for (const auto &item : m_items) {
        // Category filtering
        bool categoryMatch = false;
        switch (category) {
        case ClipboardCategory::All:
            categoryMatch = true;
            break;
        case ClipboardCategory::Screenshots:
            categoryMatch = (item.type == ClipboardItemType::Screenshot);
            break;
        case ClipboardCategory::Pinned:
            categoryMatch = item.isPinned;
            break;
        case ClipboardCategory::Images:
            categoryMatch =
                (item.type == ClipboardItemType::Image || item.type == ClipboardItemType::Screenshot);
            break;
        case ClipboardCategory::Text:
            categoryMatch = (item.type == ClipboardItemType::Text || item.type == ClipboardItemType::Link);
            break;
        case ClipboardCategory::Files:
            categoryMatch = (item.type == ClipboardItemType::File);
            break;
        }

        if (!categoryMatch)
            continue;

        // Search query filtering
        if (!query.isEmpty()) {
            bool searchMatch = false;
            if (item.textContent.toLower().contains(query))
                searchMatch = true;
            if (item.linkUrl.toLower().contains(query))
                searchMatch = true;
            if (item.fileName.toLower().contains(query))
                searchMatch = true;
            if (item.colorHex.toLower().contains(query))
                searchMatch = true;
            if (item.sourceApp.toLower().contains(query))
                searchMatch = true;
            if (!searchMatch)
                continue;
        }

        result.push_back(item);
    }

    // Sort
    if (sortOrder == SortOrder::NewestFirst) {
        std::stable_sort(result.begin(), result.end(), [](const ClipboardItem &a, const ClipboardItem &b) {
            return a.timestamp > b.timestamp;
        });
    } else if (sortOrder == SortOrder::OldestFirst) {
        std::stable_sort(result.begin(), result.end(), [](const ClipboardItem &a, const ClipboardItem &b) {
            return a.timestamp < b.timestamp;
        });
    } else if (sortOrder == SortOrder::LargestFirst) {
        std::stable_sort(result.begin(), result.end(), [](const ClipboardItem &a, const ClipboardItem &b) {
            return a.fileSizeBytes > b.fileSizeBytes;
        });
    }

    return result;
}

int ClipboardHistory::getCategoryCount(ClipboardCategory category) const {
    int count = 0;
    for (const auto &item : m_items) {
        switch (category) {
        case ClipboardCategory::All:
            count++;
            break;
        case ClipboardCategory::Screenshots:
            if (item.type == ClipboardItemType::Screenshot)
                count++;
            break;
        case ClipboardCategory::Pinned:
            if (item.isPinned)
                count++;
            break;
        case ClipboardCategory::Images:
            if (item.type == ClipboardItemType::Image || item.type == ClipboardItemType::Screenshot)
                count++;
            break;
        case ClipboardCategory::Text:
            if (item.type == ClipboardItemType::Text || item.type == ClipboardItemType::Link)
                count++;
            break;
        case ClipboardCategory::Files:
            if (item.type == ClipboardItemType::File)
                count++;
            break;
        }
    }
    return count;
}

} // namespace QuickCanvas
