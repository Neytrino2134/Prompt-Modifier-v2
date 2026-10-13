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

QImage ClipboardHistory::loadFullImage(const QUuid &id) const {
    for (const auto &item : m_items) {
        if (item.id == id) {
            if (!item.imagePath.isEmpty() && QFile::exists(item.imagePath)) {
                return QImage(item.imagePath);
            }
        }
    }
    return QImage();
}

QImage ClipboardHistory::loadThumbnail(const QUuid &id) const {
    for (const auto &item : m_items) {
        if (item.id == id) {
            if (!item.thumbnailPath.isEmpty() && QFile::exists(item.thumbnailPath)) {
                return QImage(item.thumbnailPath);
            } else if (!item.imagePath.isEmpty() && QFile::exists(item.imagePath)) {
                return QImage(item.imagePath)
                    .scaled(QSize(320, 200), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
        }
    }
    return QImage();
}

qint64 ClipboardHistory::getStorageUsageBytes() const {
    qint64 total = 0;
    for (const auto &item : m_items) {
        total += item.fileSizeBytes;
    }
    return total;
}

void ClipboardHistory::saveToDisk() {
    QJsonArray arr;
    for (const auto &item : m_items) {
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
        if (!oldFile.open(QIODevice::ReadOnly))
            return;
        QJsonDocument oldDoc = QJsonDocument::fromJson(oldFile.readAll());
        if (!oldDoc.isArray())
            return;
        for (const auto &val : oldDoc.array()) {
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
    if (!doc.isArray())
        return;

    m_items.clear();
    for (const auto &val : doc.array()) {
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
        for (const auto &s : swatchesArr)
            item.colorSwatches.append(s.toString());
        item.filePath = obj["filePath"].toString();
        item.fileName = obj["fileName"].toString();
        item.fileSizeBytes = obj["fileSizeBytes"].toVariant().toLongLong();
        item.sourceApp = obj["sourceApp"].toString();
        item.charCount = obj["charCount"].toInt();

        // Keep item if it's text/color/link or valid file
        if (item.type == ClipboardItemType::Text || item.type == ClipboardItemType::Link ||
            item.type == ClipboardItemType::ColorPalette ||
            (!item.imagePath.isEmpty() && QFile::exists(item.imagePath)) || (!item.filePath.isEmpty())) {
            m_items.push_back(item);
        }
    }
}

void ClipboardHistory::populateSampleDataIfEmpty() {
    if (!m_items.empty())
        return;

    // Generate sample gradient demo images matching concept
    auto createGradientImage = [](int w, int h, const QColor &c1, const QColor &c2,
                                  const QString &title) -> QImage {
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
    QImage landscape =
        createGradientImage(1920, 1080, QColor(40, 20, 70), QColor(240, 100, 80), "Mountain Sunset Concept");
    addItem(landscape, true, "Capture");
    if (!m_items.empty())
        m_items.front().isPinned = true;

    // 2. UI Dashboard
    QImage uiDash =
        createGradientImage(1366, 768, QColor(15, 25, 45), QColor(30, 80, 150), "PixFlow UI Dashboard");
    addItem(uiDash, true, "PixFlow");

    // 3. Robot 3D render
    QImage robotImg =
        createGradientImage(1024, 1024, QColor(10, 30, 60), QColor(0, 180, 220), "3D Assistant Character");
    addItem(robotImg, false, "Blender");

    // 4. Color Palette
    QStringList palette;
    palette << "#7A5CFF" << "#4A72FF" << "#00B4FF" << "#5CE1E6" << "#D9E2EC";
    addColorPaletteItem("#7A5CFF", palette, "Color Picker");

    // 5. Text quote
    addTextItem("Design is not just what it looks like and feels like. Design is how it works.\n— Steve Jobs",
                "Notes");

    // 6. 3D Model Chair
    QImage chairImg =
        createGradientImage(1024, 1024, QColor(30, 35, 45), QColor(70, 75, 85), "Minimalist Chair Model");
    addItem(chairImg, false, "3D Studio");
    if (!m_items.empty())
        m_items.front().isPinned = true;

    // 7. Blender logo concept
    QImage blenderImg =
        createGradientImage(512, 512, QColor(25, 28, 35), QColor(235, 115, 20), "Blender Project Asset");
    addItem(blenderImg, false, "Blender");

    // 8. Nodes graph
    QImage nodeImg =
        createGradientImage(1600, 900, QColor(20, 25, 38), QColor(80, 50, 140), "Shader Nodes Graph");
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
    QImage fontImg =
        createGradientImage(800, 400, QColor(22, 26, 35), QColor(35, 42, 58), "Aa\nInter Display 700");
    addItem(fontImg, false, "Font Book");

    saveToDisk();
}

} // namespace QuickCanvas
