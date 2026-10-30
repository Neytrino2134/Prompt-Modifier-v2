#include "IconConverterState.h"
#include <QFileInfo>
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
            slot.image = renderSize(fit != pool.cend() ? *fit : pool.last(), size, sharpen);
        }
        if (!slot.image.isNull())
            result.insert(size, slot);
    }
    return result;
}

bool IconConverterState::exportIco(const Canvas::NodeEntity& node, const QString& path, QString* error) {
    QMap<int, QImage> images;
    const auto resolved = resolve(node);
    for (auto it = resolved.cbegin(); it != resolved.cend(); ++it)
        images.insert(it.key(), it.value().image);
    if (images.isEmpty()) {
        if (error) *error = "Add at least one image first";
        return false;
    }
    return writeIco(path, images, error);
}
}
