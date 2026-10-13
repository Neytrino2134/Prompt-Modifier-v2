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

void ClipboardHistory::addItem(const QImage &image, bool isScreenshot, const QString &sourceApp) {
    if (image.isNull() || image.width() < 4 || image.height() < 4)
        return;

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
                if (!m_items[i].imagePath.isEmpty())
                    QFile::remove(m_items[i].imagePath);
                if (!m_items[i].thumbnailPath.isEmpty())
                    QFile::remove(m_items[i].thumbnailPath);
                m_items.erase(m_items.begin() + i);
            }
        }
    }

    saveToDisk();
    emit historyUpdated();
}

void ClipboardHistory::addTextItem(const QString &text, const QString &sourceApp) {
    if (text.isEmpty() || text == m_lastTextContent)
        return;
    m_lastTextContent = text;

    // Check if it is a color HEX code (e.g. #7A5CFF or 7A5CFF)
    QRegularExpression hexRegex("^#?([A-Fa-f0-9]{6}|[A-Fa-f0-9]{8}|[A-Fa-f0-9]{3})$");
    auto match = hexRegex.match(text.trimmed());
    if (match.hasMatch()) {
        QString hex = text.trimmed();
        if (!hex.startsWith('#'))
            hex.prepend('#');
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

void ClipboardHistory::addFileItem(const QString &filePath, const QString &sourceApp) {
    if (filePath.isEmpty() || !QFile::exists(filePath))
        return;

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

void ClipboardHistory::addColorPaletteItem(const QString &primaryHex, const QStringList &swatches,
                                           const QString &sourceApp) {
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

void ClipboardHistory::togglePin(const QUuid &id) {
    for (auto &item : m_items) {
        if (item.id == id) {
            item.isPinned = !item.isPinned;
            saveToDisk();
            emit historyUpdated();
            return;
        }
    }
}

void ClipboardHistory::deleteItem(const QUuid &id) {
    for (auto it = m_items.begin(); it != m_items.end(); ++it) {
        if (it->id == id) {
            if (!it->imagePath.isEmpty())
                QFile::remove(it->imagePath);
            if (!it->thumbnailPath.isEmpty())
                QFile::remove(it->thumbnailPath);
            m_items.erase(it);
            saveToDisk();
            emit historyUpdated();
            return;
        }
    }
}

void ClipboardHistory::clearUnpinned() {
    std::erase_if(m_items, [](const ClipboardItem &item) {
        if (!item.isPinned) {
            if (!item.imagePath.isEmpty())
                QFile::remove(item.imagePath);
            if (!item.thumbnailPath.isEmpty())
                QFile::remove(item.thumbnailPath);
            return true;
        }
        return false;
    });
    saveToDisk();
    emit historyUpdated();
}

void ClipboardHistory::clearAll() {
    for (const auto &item : m_items) {
        if (!item.imagePath.isEmpty())
            QFile::remove(item.imagePath);
        if (!item.thumbnailPath.isEmpty())
            QFile::remove(item.thumbnailPath);
    }
    m_items.clear();
    saveToDisk();
    emit historyUpdated();
}

} // namespace QuickCanvas
