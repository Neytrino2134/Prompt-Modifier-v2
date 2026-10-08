#pragma once

#include <QObject>
#include <QImage>
#include <QDateTime>
#include <QUuid>
#include <QStringList>
#include <vector>

namespace QuickCanvas {

enum class ClipboardItemType {
    Image,
    Screenshot,
    Text,
    Link,
    File,
    ColorPalette
};

enum class ClipboardCategory {
    All,
    Screenshots,
    Pinned,
    Images,
    Text,
    Files
};

enum class SortOrder {
    NewestFirst,
    OldestFirst,
    LargestFirst
};

struct ClipboardItem {
    QUuid id;
    ClipboardItemType type{ClipboardItemType::Image};
    QDateTime timestamp;
    QSize dimensions;
    QString imagePath;
    QString thumbnailPath;
    bool isPinned{false};
    QString textContent;
    QString linkUrl;
    QString colorHex;
    QStringList colorSwatches;
    QString filePath;
    QString fileName;
    qint64 fileSizeBytes{0};
    QString sourceApp;
    int charCount{0};
};

class ClipboardHistory : public QObject {
    Q_OBJECT

public:
    static ClipboardHistory& instance();

    void initialize();
    const std::vector<ClipboardItem>& getItems() const { return m_items; }

    std::vector<ClipboardItem> getFilteredItems(
        ClipboardCategory category = ClipboardCategory::All,
        const QString& searchQuery = "",
        SortOrder sortOrder = SortOrder::NewestFirst
    ) const;

    int getCategoryCount(ClipboardCategory category) const;
    qint64 getStorageUsageBytes() const;

    void addItem(const QImage& image, bool isScreenshot = false, const QString& sourceApp = "");
    void addTextItem(const QString& text, const QString& sourceApp = "");
    void addFileItem(const QString& filePath, const QString& sourceApp = "");
    void addColorPaletteItem(const QString& primaryHex, const QStringList& swatches, const QString& sourceApp = "");

    void togglePin(const QUuid& id);
    void deleteItem(const QUuid& id);
    void clearUnpinned();
    void clearAll();

    QImage loadFullImage(const QUuid& id) const;
    QImage loadThumbnail(const QUuid& id) const;

    ClipboardItem getItem(const QUuid& id) const;

signals:
    void historyUpdated();

private:
    ClipboardHistory();
    ~ClipboardHistory() override = default;

    void loadFromDisk();
    void saveToDisk();
    void onClipboardChanged();
    void populateSampleDataIfEmpty();

    QString m_storageDir;
    std::vector<ClipboardItem> m_items;
    QByteArray m_lastImageHash;
    QString m_lastTextContent;
    int m_maxItems{200};
};

} // namespace QuickCanvas
