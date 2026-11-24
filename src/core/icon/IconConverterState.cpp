#include "IconConverterState.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

namespace Core::Icon {
namespace {
std::string slotKey(int size) { return "icon_slot_" + std::to_string(size); }
int longSide(const QImage& image) { return std::max(image.width(), image.height()); }
}

QString IconConverterState::slotPath(const Canvas::NodeEntity& node, int size) {
    return QString::fromStdString(node.getProperty(slotKey(size), ""));
}
void IconConverterState::setSlotPath(Canvas::NodeEntity& node, int size, const QString& path) {
    node.setProperty(slotKey(size), path.toStdString());
}
QString IconConverterState::sourcePath(const Canvas::NodeEntity& node) {
    return QString::fromStdString(node.getProperty("icon_source", ""));
}
void IconConverterState::setSourcePath(Canvas::NodeEntity& node, const QString& path) {
    node.setProperty("icon_source", path.toStdString());
}
QStringList IconConverterState::connected(const Canvas::NodeEntity& node) {
    QStringList paths;
    const auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(node.getProperty("icon_connected", "[]")));
    for (const auto& value : doc.array())
        if (!value.toString().isEmpty())
            paths << value.toString();
    return paths;
}
bool IconConverterState::sharpen(const Canvas::NodeEntity& node) {
    return node.getProperty("icon_sharpen", "1") != "0";
}
void IconConverterState::setSharpen(Canvas::NodeEntity& node, bool value) {
    node.setProperty("icon_sharpen", value ? "1" : "0");
}
ReduceOptions IconConverterState::reduceOptions(const Canvas::NodeEntity& node, int size) {
    ReduceOptions options;
    const QString color = QString::fromStdString(node.getProperty("icon_main_color", ""));
    if (!color.isEmpty()) options.mainColor = QColor(color);
    options.priority = std::clamp(QString::fromStdString(node.getProperty("icon_priority", "60")).toInt(), 0, 100);
    const std::string suffix = "_" + std::to_string(size);
    options.threshold = std::clamp(QString::fromStdString(node.getProperty("icon_alpha" + suffix, "50")).toInt(), 1, 100);
    options.alphaCut = node.getProperty("icon_alpha_on" + suffix, "0") == "1";
    options.smart = node.getProperty("icon_smart" + suffix, "1") != "0";
    options.smoothing = std::clamp(QString::fromStdString(node.getProperty("icon_smooth", "1")).toInt(), 0, 3);
    return options;
}
void IconConverterState::setReduceOptions(Canvas::NodeEntity& node, int size, const ReduceOptions& options) {
    node.setProperty("icon_main_color", options.mainColor.isValid() ? options.mainColor.name().toStdString() : std::string());
    node.setProperty("icon_priority", std::to_string(options.priority));
    const std::string suffix = "_" + std::to_string(size);
    node.setProperty("icon_alpha" + suffix, std::to_string(options.threshold));
    node.setProperty("icon_alpha_on" + suffix, options.alphaCut ? "1" : "0");
    node.setProperty("icon_smart" + suffix, options.smart ? "1" : "0");
    node.setProperty("icon_smooth", std::to_string(options.smoothing));
}
QList<int> IconConverterState::smoothSizes(const Canvas::NodeEntity& node) {
    QList<int> sizes;
    for (const QString& part : QString::fromStdString(node.getProperty("icon_aa_sizes", "")).split(',', Qt::SkipEmptyParts))
        if (const int size = part.trimmed().toInt(); Sizes.contains(size) && !sizes.contains(size)) sizes << size;
    return sizes;
}
void IconConverterState::setSmoothSizes(Canvas::NodeEntity& node, const QList<int>& sizes) {
    QStringList parts;
    for (int size : Sizes) if (sizes.contains(size)) parts << QString::number(size);
    node.setProperty("icon_aa_sizes", parts.join(',').toStdString());
}
bool IconConverterState::smoothingOn(const Canvas::NodeEntity& node, int size) {
    return smoothSizes(node).contains(size);
}
int IconConverterState::smoothingStrength(const Canvas::NodeEntity& node) {
    return std::clamp(QString::fromStdString(node.getProperty("icon_aa_strength", "40")).toInt(), 1, 100);
}
void IconConverterState::setSmoothingStrength(Canvas::NodeEntity& node, int strength) {
    node.setProperty("icon_aa_strength", std::to_string(std::clamp(strength, 1, 100)));
}
QImage IconConverterState::conversionSource(const Canvas::NodeEntity& node, int size) {
    QList<QImage> pool;
    for (int s : Sizes) {
        if (s == size) continue;
        const QString path = slotPath(node, s);
        if (const QImage image(path); !path.isEmpty() && !image.isNull()) pool << image;
    }
    for (const auto& path : connected(node))
        if (const QImage image(path); !image.isNull() && !(image.width() == size && image.height() == size)) pool << image;
    if (const QString source = sourcePath(node); !source.isEmpty())
        if (const QImage image(source); !image.isNull()) pool << image;
    if (pool.isEmpty()) return {};
    std::sort(pool.begin(), pool.end(), [](const QImage& a, const QImage& b) { return longSide(a) < longSide(b); });
    const auto fit = std::find_if(pool.cbegin(), pool.cend(), [size](const QImage& image) { return longSide(image) >= size; });
    return fit != pool.cend() ? *fit : pool.last();
}
QString IconConverterState::name(const Canvas::NodeEntity& node) {
    return QString::fromStdString(node.getProperty("icon_name", "")).trimmed();
}
void IconConverterState::setName(Canvas::NodeEntity& node, const QString& name) {
    node.setProperty("icon_name", name.trimmed().toStdString());
}
QString IconConverterState::fileSafeName(const QString& name) {
    QString safe = name.trimmed();
    for (const QChar c : QString("\\/:*?\"<>|")) safe.remove(c);
    return safe.trimmed();
}
QString IconConverterState::lastPath(const Canvas::NodeEntity& node) {
    return QString::fromStdString(node.getProperty("icon_last_path", ""));
}
void IconConverterState::setLastPath(Canvas::NodeEntity& node, const QString& path) {
    node.setProperty("icon_last_path", path.toStdString());
}

bool IconConverterState::hasAnyImage(const Canvas::NodeEntity& node) {
    if (!sourcePath(node).isEmpty() || !connected(node).isEmpty())
        return true;
    for (int size : Sizes)
        if (!slotPath(node, size).isEmpty())
            return true;
    return false;
}

QMap<int, IconConverterState::Slot> IconConverterState::resolve(const Canvas::NodeEntity& node) {
    QMap<int, Slot> result;
    QMap<int, QImage> manual;
    QList<QImage> pool;  // images that can feed auto-generated sizes
    for (int size : Sizes) {
        const QString path = slotPath(node, size);
        QImage image = path.isEmpty() ? QImage() : QImage(path);
        if (image.isNull())
            continue;
        manual.insert(size, image);
        pool << image;
    }
    QMap<int, QImage> exact;
    for (const auto& path : connected(node)) {
        const QImage image(path);
        if (image.isNull())
            continue;
        pool << image;
        if (image.width() == image.height() && Sizes.contains(image.width()) && !exact.contains(image.width()))
            exact.insert(image.width(), image);
    }
    if (const QString source = sourcePath(node); !source.isEmpty())
        if (const QImage image(source); !image.isNull())
            pool << image;
    std::sort(pool.begin(), pool.end(), [](const QImage& a, const QImage& b) { return longSide(a) < longSide(b); });

    const bool sharpen = IconConverterState::sharpen(node);
    for (int size : Sizes) {
        Slot slot;
        if (manual.contains(size)) {
            slot.image = renderSize(manual.value(size), size, false);
            slot.custom = true;
        } else if (exact.contains(size)) {
            slot.image = renderSize(exact.value(size), size, false);
            slot.custom = true;
        } else if (!pool.isEmpty()) {
            const auto fit = std::find_if(pool.cbegin(), pool.cend(), [size](const QImage& image) { return longSide(image) >= size; });
            slot.image = renderSize(fit != pool.cend() ? *fit : pool.last(), size, sharpen, reduceOptions(node, size));
        }
        if (!slot.image.isNull())
            result.insert(size, slot);
    }
    return result;
}

QMap<int, IconConverterState::Slot> IconConverterState::resolveCached(const Canvas::NodeEntity& node) {
    struct Entry {
        QString key;
        QMap<int, Slot> result;
    };
    static QHash<quint64, Entry> cache;
    const auto stamp = [](const QString& path) {
        return path.isEmpty() ? QString() : path + "|" + QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    };
    QStringList parts{sharpen(node) ? "1" : "0", stamp(sourcePath(node))};
    for (int size : Sizes)
        parts << stamp(slotPath(node, size)) << reduceOptions(node, size).key();
    for (const auto& path : connected(node))
        parts << stamp(path);
    const QString key = parts.join('\n');
    auto& entry = cache[quint64(node.getId())];
    if (entry.key != key || (entry.result.isEmpty() && hasAnyImage(node))) {
        entry.key = key;
        entry.result = resolve(node);
    }
    return entry.result;
}

QString IconConverterState::path256(const Canvas::NodeEntity& node) {
    if (const QString slot = slotPath(node, 256); !slot.isEmpty() && QFileInfo::exists(slot))
        return slot;
    for (const auto& path : connected(node)) {
        const QSize size = QImageReader(path).size();
        if (size.width() == 256 && size.height() == 256)
            return path;
    }
    return sourcePath(node);
}

bool IconConverterState::convertFrom256(Canvas::NodeEntity& node, QString* error) {
    const QString base = path256(node);
    if (base.isEmpty() || !QFileInfo::exists(base)) {
        if (error) *error = "Load a 256 x 256 image first";
        return false;
    }
    for (int size : Sizes)
        if (size < 256)
            setSlotPath(node, size, {});
    setSourcePath(node, base);
    return true;
}

int IconConverterState::loadIco(Canvas::NodeEntity& node, const QString& icoPath, const QString& directory, QString* error) {
    QImageReader reader(icoPath);
    const int count = reader.imageCount();
    if (count <= 0) {
        if (error) *error = "Cannot read " + icoPath;
        return 0;
    }
    QDir().mkpath(directory);
    const QString base = QFileInfo(icoPath).completeBaseName();
    const qint64 stamp = QDateTime::currentMSecsSinceEpoch();
    QMap<int, QImage> frames;
    QImage largestOther;
    for (int i = 0; i < count; ++i) {
        QImageReader entry(icoPath);
        entry.jumpToImage(i);
        const QImage image = entry.read();
        if (image.isNull())
            continue;
        if (image.width() == image.height() && Sizes.contains(image.width())) {
            if (!frames.contains(image.width()) || frames.value(image.width()).depth() < image.depth())
                frames.insert(image.width(), image);
        } else if (std::max(image.width(), image.height()) > std::max(largestOther.width(), largestOther.height()))
            largestOther = image;
    }
    if (frames.isEmpty() && largestOther.isNull()) {
        if (error) *error = "No images in " + icoPath;
        return 0;
    }
    clearAll(node);
    const auto save = [&](const QImage& image, const QString& tag) {
        const QString file = QDir(directory).filePath(QString("%1_%2_%3.png").arg(base, tag).arg(stamp));
        return image.save(file, "PNG") ? file : QString();
    };
    for (auto it = frames.cbegin(); it != frames.cend(); ++it)
        setSlotPath(node, it.key(), save(it.value(), QString::number(it.key())));
    if (frames.isEmpty() && !largestOther.isNull())
        setSourcePath(node, save(largestOther, "master"));
    return frames.isEmpty() ? 1 : int(frames.size());
}

void IconConverterState::clearAll(Canvas::NodeEntity& node) {
    for (int size : Sizes)
        setSlotPath(node, size, {});
    setSourcePath(node, {});
}

QMap<int, IconConverterState::Slot> IconConverterState::outputSlots(const Canvas::NodeEntity& node) {
    auto smoothed = resolveCached(node);
    const int strength = smoothingStrength(node);
    for (auto it = smoothed.begin(); it != smoothed.end(); ++it)
        if (smoothingOn(node, it.key()) && !it->image.isNull())
            it->image = smoothResult(it->image, strength);
    return smoothed;
}

bool IconConverterState::exportPngs(const Canvas::NodeEntity& node, const QString& directory, QString* error) {
    const auto resolved = outputSlots(node);
    if (resolved.isEmpty()) {
        if (error) *error = "Add at least one image first";
        return false;
    }
    QDir().mkpath(directory);
    for (auto it = resolved.cbegin(); it != resolved.cend(); ++it)
        if (!it.value().image.save(QDir(directory).filePath(QString("icon_%1.png").arg(it.key())), "PNG")) {
            if (error) *error = "Cannot write to " + directory;
            return false;
        }
    return true;
}

bool IconConverterState::exportIco(const Canvas::NodeEntity& node, const QString& path, QString* error) {
    QMap<int, QImage> images;
    const auto resolved = outputSlots(node);
    for (auto it = resolved.cbegin(); it != resolved.cend(); ++it)
        images.insert(it.key(), it.value().image);
    if (images.isEmpty()) {
        if (error) *error = "Add at least one image first";
        return false;
    }
    return writeIco(path, images, error);
}
}
