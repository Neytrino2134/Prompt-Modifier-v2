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

ClipboardHistory& ClipboardHistory::instance() {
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
    if (property("initialized").toBool()) return;
    setProperty("initialized", true);
    loadFromDisk();

    auto clipboard = QGuiApplication::clipboard();
    if (clipboard) {
        connect(clipboard, &QClipboard::dataChanged, this, &ClipboardHistory::onClipboardChanged, Qt::UniqueConnection);
    }
}

void ClipboardHistory::onClipboardChanged() {
    auto clipboard = QGuiApplication::clipboard();
    if (!clipboard) return;

    const QMimeData* mime = clipboard->mimeData();
    if (!mime) return;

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
        for (const auto& url : urls) {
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

void ClipboardHistory::addItem(const QImage& image, bool isScreenshot, const QString& sourceApp) {
    if (image.isNull() || image.width() < 4 || image.height() < 4) return;

    QByteArray ba;
    QBuffer buffer(&ba);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    QByteArray hash = QCryptographicHash::hash(ba, QCryptographicHash::Md5);

    if (hash == m_lastImageHash) {
        return;
    }
    m_lastImageHash = hash;

    QUuid id = QUuid::createUuid();
    QString idStr = id.toString(QUuid::WithoutBraces);

    QString imgPath = m_storageDir + "/" + idStr + ".png";
    QString thumbPath = m_storageDir + "/" + idStr + "_thumb.png";

    image.save(imgPath, "PNG");

    QImage thumb = image.scaled(QSize(320, 200), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    thumb.save(thumbPath, "PNG");

    ClipboardItem item;
    item.id = id;
    item.type = isScreenshot ? ClipboardItemType::Screenshot : ClipboardItemType::Image;
    item.timestamp = QDateTime::currentDateTime();
    item.dimensions = image.size();
    item.imagePath = imgPath;
    item.thumbnailPath = thumbPath;
    item.isPinned = false;
    item.sourceApp = sourceApp;
    item.fileSizeBytes = QFileInfo(imgPath).size() + QFileInfo(thumbPath).size();

    m_items.insert(m_items.begin(), item);

    // Enforce max item count
    if (static_cast<int>(m_items.size()) > m_maxItems) {
        for (int i = static_cast<int>(m_items.size()) - 1; i >= m_maxItems; --i) {
            if (!m_items[i].isPinned) {
                if (!m_items[i].imagePath.isEmpty()) QFile::remove(m_items[i].imagePath);
                if (!m_items[i].thumbnailPath.isEmpty()) QFile::remove(m_items[i].thumbnailPath);
                m_items.erase(m_items.begin() + i);
            }
        }
    }

    saveToDisk();
    emit historyUpdated();
}

void ClipboardHistory::addTextItem(const QString& text, const QString& sourceApp) {
    if (text.isEmpty() || text == m_lastTextContent) return;
    m_lastTextContent = text;

    // Check if it is a color HEX code (e.g. #7A5CFF or 7A5CFF)
    QRegularExpression hexRegex("^#?([A-Fa-f0-9]{6}|[A-Fa-f0-9]{8}|[A-Fa-f0-9]{3})$");
    auto match = hexRegex.match(text.trimmed());
    if (match.hasMatch()) {
        QString hex = text.trimmed();
        if (!hex.startsWith('#')) hex.prepend('#');
        QColor col(hex);
        if (col.isValid()) {
            QStringList swatches;
            swatches << col.name(QColor::HexRgb).toUpper();
            swatches << col.lighter(130).name(QColor::HexRgb).toUpper();
            swatches << col.lighter(160).name(QColor::HexRgb).toUpper();
            swatches << col.darker(130).name(QColor::HexRgb).toUpper();
            swatches << col.darker(160).name(QColor::HexRgb).toUpper();
            addColorPaletteItem(hex.toUpper(), swatches, sourceApp);
            return;
        }
    }

    // Check if URL
    bool isLink = text.startsWith("http://", Qt::CaseInsensitive) || 
                 text.startsWith("https://", Qt::CaseInsensitive) || 
                 text.startsWith("www.", Qt::CaseInsensitive);

    ClipboardItem item;
    item.id = QUuid::createUuid();
    item.type = isLink ? ClipboardItemType::Link : ClipboardItemType::Text;
    item.timestamp = QDateTime::currentDateTime();
    item.textContent = text;
    item.linkUrl = isLink ? text : "";
    item.charCount = text.length();
    item.fileSizeBytes = text.toUtf8().size();
    item.isPinned = false;
    item.sourceApp = sourceApp;

    m_items.insert(m_items.begin(), item);
    saveToDisk();
    emit historyUpdated();
}

void ClipboardHistory::addFileItem(const QString& filePath, const QString& sourceApp) {
    if (filePath.isEmpty() || !QFile::exists(filePath)) return;

    QFileInfo fi(filePath);

    // If it's an image file, add as Image
    QString ext = fi.suffix().toLower();
    if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp") {
        QImage img(filePath);
        if (!img.isNull()) {
            addItem(img, false, sourceApp);
            return;
        }
    }

    ClipboardItem item;
    item.id = QUuid::createUuid();
    item.type = ClipboardItemType::File;
    item.timestamp = QDateTime::currentDateTime();
    item.filePath = filePath;
    item.fileName = fi.fileName();
    item.fileSizeBytes = fi.size();
    item.isPinned = false;
    item.sourceApp = sourceApp;

    m_items.insert(m_items.begin(), item);
    saveToDisk();
    emit historyUpdated();
}

void ClipboardHistory::addColorPaletteItem(const QString& primaryHex, const QStringList& swatches, const QString& sourceApp) {
    ClipboardItem item;
    item.id = QUuid::createUuid();
    item.type = ClipboardItemType::ColorPalette;
    item.timestamp = QDateTime::currentDateTime();
    item.colorHex = primaryHex;
    item.colorSwatches = swatches;
    item.dimensions = QSize(640, 320);
    item.isPinned = false;
    item.sourceApp = sourceApp;

    m_items.insert(m_items.begin(), item);
    saveToDisk();
    emit historyUpdated();
}

void ClipboardHistory::togglePin(const QUuid& id) {
    for (auto& item : m_items) {
        if (item.id == id) {
            item.isPinned = !item.isPinned;
            saveToDisk();
            emit historyUpdated();
            return;
        }
    }
}

void ClipboardHistory::deleteItem(const QUuid& id) {
    for (auto it = m_items.begin(); it != m_items.end(); ++it) {
        if (it->id == id) {
            if (!it->imagePath.isEmpty()) QFile::remove(it->imagePath);
            if (!it->thumbnailPath.isEmpty()) QFile::remove(it->thumbnailPath);
            m_items.erase(it);
            saveToDisk();
            emit historyUpdated();
            return;
        }
    }
}

void ClipboardHistory::clearUnpinned() {
    std::erase_if(m_items, [](const ClipboardItem& item) {
        if (!item.isPinned) {
            if (!item.imagePath.isEmpty()) QFile::remove(item.imagePath);
            if (!item.thumbnailPath.isEmpty()) QFile::remove(item.thumbnailPath);
            return true;
        }
        return false;
    });
    saveToDisk();
    emit historyUpdated();
}

void ClipboardHistory::clearAll() {
    for (const auto& item : m_items) {
        if (!item.imagePath.isEmpty()) QFile::remove(item.imagePath);
        if (!item.thumbnailPath.isEmpty()) QFile::remove(item.thumbnailPath);
    }
    m_items.clear();
    saveToDisk();
    emit historyUpdated();
}

QImage ClipboardHistory::loadFullImage(const QUuid& id) const {
    for (const auto& item : m_items) {
        if (item.id == id) {
            if (!item.imagePath.isEmpty() && QFile::exists(item.imagePath)) {
                return QImage(item.imagePath);
            }
        }
    }
    return QImage();
}

QImage ClipboardHistory::loadThumbnail(const QUuid& id) const {
    for (const auto& item : m_items) {
        if (item.id == id) {
            if (!item.thumbnailPath.isEmpty() && QFile::exists(item.thumbnailPath)) {
                return QImage(item.thumbnailPath);
            } else if (!item.imagePath.isEmpty() && QFile::exists(item.imagePath)) {
                return QImage(item.imagePath).scaled(QSize(320, 200), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
        }
    }
    return QImage();
}

ClipboardItem ClipboardHistory::getItem(const QUuid& id) const {
    for (const auto& item : m_items) {
        if (item.id == id) return item;
    }
    return ClipboardItem{};
}

std::vector<ClipboardItem> ClipboardHistory::getFilteredItems(
    ClipboardCategory category,
    const QString& searchQuery,
    SortOrder sortOrder
) const {
    std::vector<ClipboardItem> result;
    QString query = searchQuery.trimmed().toLower();

    for (const auto& item : m_items) {
        // Category filtering
        bool categoryMatch = false;
        switch (category) {
            case ClipboardCategory::All: categoryMatch = true; break;
            case ClipboardCategory::Screenshots: categoryMatch = (item.type == ClipboardItemType::Screenshot); break;
            case ClipboardCategory::Pinned: categoryMatch = item.isPinned; break;
            case ClipboardCategory::Images: categoryMatch = (item.type == ClipboardItemType::Image || item.type == ClipboardItemType::Screenshot); break;
            case ClipboardCategory::Text: categoryMatch = (item.type == ClipboardItemType::Text || item.type == ClipboardItemType::Link); break;
            case ClipboardCategory::Files: categoryMatch = (item.type == ClipboardItemType::File); break;
        }

        if (!categoryMatch) continue;

        // Search query filtering
        if (!query.isEmpty()) {
            bool searchMatch = false;
            if (item.textContent.toLower().contains(query)) searchMatch = true;
            if (item.linkUrl.toLower().contains(query)) searchMatch = true;
            if (item.fileName.toLower().contains(query)) searchMatch = true;
            if (item.colorHex.toLower().contains(query)) searchMatch = true;
            if (item.sourceApp.toLower().contains(query)) searchMatch = true;
            if (!searchMatch) continue;
        }

        result.push_back(item);
    }

    // Sort
    if (sortOrder == SortOrder::NewestFirst) {
        std::stable_sort(result.begin(), result.end(), [](const ClipboardItem& a, const ClipboardItem& b) {
            return a.timestamp > b.timestamp;
        });
    } else if (sortOrder == SortOrder::OldestFirst) {
        std::stable_sort(result.begin(), result.end(), [](const ClipboardItem& a, const ClipboardItem& b) {
            return a.timestamp < b.timestamp;
        });
    } else if (sortOrder == SortOrder::LargestFirst) {
        std::stable_sort(result.begin(), result.end(), [](const ClipboardItem& a, const ClipboardItem& b) {
            return a.fileSizeBytes > b.fileSizeBytes;
        });
    }

    return result;
}

int ClipboardHistory::getCategoryCount(ClipboardCategory category) const {
    int count = 0;
    for (const auto& item : m_items) {
        switch (category) {
            case ClipboardCategory::All: count++; break;
            case ClipboardCategory::Screenshots: if (item.type == ClipboardItemType::Screenshot) count++; break;
            case ClipboardCategory::Pinned: if (item.isPinned) count++; break;
            case ClipboardCategory::Images: if (item.type == ClipboardItemType::Image || item.type == ClipboardItemType::Screenshot) count++; break;
            case ClipboardCategory::Text: if (item.type == ClipboardItemType::Text || item.type == ClipboardItemType::Link) count++; break;
            case ClipboardCategory::Files: if (item.type == ClipboardItemType::File) count++; break;
        }
    }
    return count;
}

qint64 ClipboardHistory::getStorageUsageBytes() const {
    qint64 total = 0;
    for (const auto& item : m_items) {
        total += item.fileSizeBytes;
    }
    return total;
}

void ClipboardHistory::saveToDisk() {
    QJsonArray arr;
    for (const auto& item : m_items) {
        QJsonObject obj;
        obj["id"] = item.id.toString();
        obj["type"] = static_cast<int>(item.type);
        obj["timestamp"] = item.timestamp.toString(Qt::ISODate);
        obj["width"] = item.dimensions.width();
        obj["height"] = item.dimensions.height();
        obj["imagePath"] = item.imagePath;
        obj["thumbPath"] = item.thumbnailPath;
        obj["isPinned"] = item.isPinned;
        obj["textContent"] = item.textContent;
        obj["linkUrl"] = item.linkUrl;
        obj["colorHex"] = item.colorHex;
        obj["colorSwatches"] = QJsonArray::fromStringList(item.colorSwatches);
        obj["filePath"] = item.filePath;
        obj["fileName"] = item.fileName;
        obj["fileSizeBytes"] = item.fileSizeBytes;
        obj["sourceApp"] = item.sourceApp;
        obj["charCount"] = item.charCount;
        arr.append(obj);
    }

    QJsonDocument doc(arr);
    QFile file(m_storageDir + "/history_v2.json");
    if (file.open(QIODevice::WriteOnly)) {
        file.write(doc.toJson(QJsonDocument::Compact));
    }
}

void ClipboardHistory::loadFromDisk() {
    QFile file(m_storageDir + "/history_v2.json");
    if (!file.open(QIODevice::ReadOnly)) {
        // Fallback to older history.json if present
        QFile oldFile(m_storageDir + "/history.json");
        if (!oldFile.open(QIODevice::ReadOnly)) return;
        QJsonDocument oldDoc = QJsonDocument::fromJson(oldFile.readAll());
        if (!oldDoc.isArray()) return;
        for (const auto& val : oldDoc.array()) {
            QJsonObject obj = val.toObject();
            ClipboardItem item;
            item.id = QUuid::fromString(obj["id"].toString());
            item.type = ClipboardItemType::Image;
            item.timestamp = QDateTime::fromString(obj["timestamp"].toString(), Qt::ISODate);
            item.dimensions = QSize(obj["width"].toInt(), obj["height"].toInt());
            item.imagePath = obj["imagePath"].toString();
            item.thumbnailPath = obj["thumbPath"].toString();
            item.isPinned = obj["isPinned"].toBool();
            item.sourceApp = obj["sourceApp"].toString();
            if (QFile::exists(item.imagePath)) {
                item.fileSizeBytes = QFileInfo(item.imagePath).size();
                m_items.push_back(item);
            }
        }
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) return;

    m_items.clear();
    for (const auto& val : doc.array()) {
        QJsonObject obj = val.toObject();
        ClipboardItem item;
        item.id = QUuid::fromString(obj["id"].toString());
        item.type = static_cast<ClipboardItemType>(obj["type"].toInt(0));
        item.timestamp = QDateTime::fromString(obj["timestamp"].toString(), Qt::ISODate);
        item.dimensions = QSize(obj["width"].toInt(), obj["height"].toInt());
        item.imagePath = obj["imagePath"].toString();
        item.thumbnailPath = obj["thumbPath"].toString();
        item.isPinned = obj["isPinned"].toBool();
        item.textContent = obj["textContent"].toString();
        item.linkUrl = obj["linkUrl"].toString();
        item.colorHex = obj["colorHex"].toString();
        QJsonArray swatchesArr = obj["colorSwatches"].toArray();
        for (const auto& s : swatchesArr) item.colorSwatches.append(s.toString());
        item.filePath = obj["filePath"].toString();
        item.fileName = obj["fileName"].toString();
        item.fileSizeBytes = obj["fileSizeBytes"].toVariant().toLongLong();
        item.sourceApp = obj["sourceApp"].toString();
        item.charCount = obj["charCount"].toInt();

        // Keep item if it's text/color/link or valid file
        if (item.type == ClipboardItemType::Text || 
            item.type == ClipboardItemType::Link || 
            item.type == ClipboardItemType::ColorPalette ||
            (!item.imagePath.isEmpty() && QFile::exists(item.imagePath)) ||
            (!item.filePath.isEmpty())) {
            m_items.push_back(item);
        }
    }
}

void ClipboardHistory::populateSampleDataIfEmpty() {
    if (!m_items.empty()) return;

    // Generate sample gradient demo images matching concept
    auto createGradientImage = [](int w, int h, const QColor& c1, const QColor& c2, const QString& title) -> QImage {
        QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient grad(0, 0, w, h);
        grad.setColorAt(0, c1);
        grad.setColorAt(1, c2);
        p.fillRect(img.rect(), grad);

        p.setPen(QColor(255, 255, 255, 180));
        QFont font = p.font();
        font.setBold(true);
        font.setPointSize(14);
        p.setFont(font);
        p.drawText(img.rect(), Qt::AlignCenter, title);
        return img;
    };

    // 1. Mountain landscape screenshot
    QImage landscape = createGradientImage(1920, 1080, QColor(40, 20, 70), QColor(240, 100, 80), "Mountain Sunset Concept");
    addItem(landscape, true, "Capture");
    if (!m_items.empty()) m_items.front().isPinned = true;

    // 2. UI Dashboard
    QImage uiDash = createGradientImage(1366, 768, QColor(15, 25, 45), QColor(30, 80, 150), "PixFlow UI Dashboard");
    addItem(uiDash, true, "PixFlow");

    // 3. Robot 3D render
    QImage robotImg = createGradientImage(1024, 1024, QColor(10, 30, 60), QColor(0, 180, 220), "3D Assistant Character");
    addItem(robotImg, false, "Blender");

    // 4. Color Palette
    QStringList palette;
    palette << "#7A5CFF" << "#4A72FF" << "#00B4FF" << "#5CE1E6" << "#D9E2EC";
    addColorPaletteItem("#7A5CFF", palette, "Color Picker");

    // 5. Text quote
    addTextItem("Design is not just what it looks like and feels like. Design is how it works.\n— Steve Jobs", "Notes");

    // 6. 3D Model Chair
    QImage chairImg = createGradientImage(1024, 1024, QColor(30, 35, 45), QColor(70, 75, 85), "Minimalist Chair Model");
    addItem(chairImg, false, "3D Studio");
    if (!m_items.empty()) m_items.front().isPinned = true;

    // 7. Blender logo concept
    QImage blenderImg = createGradientImage(512, 512, QColor(25, 28, 35), QColor(235, 115, 20), "Blender Project Asset");
    addItem(blenderImg, false, "Blender");

    // 8. Nodes graph
    QImage nodeImg = createGradientImage(1600, 900, QColor(20, 25, 38), QColor(80, 50, 140), "Shader Nodes Graph");
    addItem(nodeImg, true, "Compositor");

    // 9. File item
    ClipboardItem fileItem;
    fileItem.id = QUuid::createUuid();
    fileItem.type = ClipboardItemType::File;
    fileItem.timestamp = QDateTime::currentDateTime().addSecs(-10800);
    fileItem.fileName = "Project.blend";
    fileItem.filePath = "C:/Projects/3D/Project.blend";
    fileItem.fileSizeBytes = 3565158; // 3.4 MB
    fileItem.isPinned = false;
    m_items.push_back(fileItem);

    // 10. ArtStation Link
    addTextItem("https://www.artstation.com/artwork/pixflow-concept", "Browser");

    // 11. Typography Font Card
    QImage fontImg = createGradientImage(800, 400, QColor(22, 26, 35), QColor(35, 42, 58), "Aa\nInter Display 700");
    addItem(fontImg, false, "Font Book");

    saveToDisk();
}

} // namespace QuickCanvas
