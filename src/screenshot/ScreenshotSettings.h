#pragma once
#include "services/StoragePaths.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QSaveFile>
#include <QScreen>
#include <QSettings>
#include <QtMath>

// Screenshot options shared by PromptModifier2 (Settings > ScreenShots) and PromptModifierScreenshot.
// Hotkeys live in the shared shortcut registry (ids below), everything else in QSettings.
namespace ScreenshotTool::Settings {
inline const QString AreaCommandId=QStringLiteral("global.capture");
inline const QString ScreenCommandId=QStringLiteral("global.capture_screen");
// Which monitor the full-screen capture takes.
enum Display { DisplayBoth = 0, DisplayFirst = 1, DisplaySecond = 2 };

inline QSettings store() { return QSettings("PromptModifier2", "PromptModifierApp"); }
inline int display() {
    const int value = store().value("screenshot/display", DisplayFirst).toInt();
    return value >= DisplayBoth && value <= DisplaySecond ? value : DisplayFirst;
}
inline void setDisplay(int value) { store().setValue("screenshot/display", value); }
inline bool customFolderEnabled() { return store().value("screenshot/custom_folder_enabled", false).toBool(); }
inline QString customFolder() { return store().value("screenshot/custom_folder").toString().trimmed(); }
inline void setCustomFolder(bool enabled, const QString& folder) {
    auto settings = store();
    settings.setValue("screenshot/custom_folder_enabled", enabled);
    settings.setValue("screenshot/custom_folder", folder.trimmed());
}
inline QString defaultFolder() { return Services::StoragePaths::directory(Services::StoragePaths::Category::Screenshots); }
// The folder screenshots are saved to; falls back to the default one when the custom folder is unusable.
inline QString folder() {
    if (customFolderEnabled()) {
        const QString path = QDir::cleanPath(QDir::fromNativeSeparators(customFolder()));
        if (!path.isEmpty() && QDir::isAbsolutePath(path) && QDir().mkpath(path)) return path;
    }
    return defaultFolder();
}
// "<prefix>_yyyy-MM-dd_HH-mm-ss.png", numbered when the name is taken.
inline QString uniquePath(const QString& prefix = QStringLiteral("Screenshot")) {
    const QString dir = folder();
    if (dir.isEmpty()) return {};
    const QString base = prefix + "_" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    QString path = QDir(dir).filePath(base + ".png");
    for (int i = 1; QFileInfo::exists(path); ++i) path = QDir(dir).filePath(base + QString("_%1.png").arg(i));
    return path;
}
inline QString save(const QImage& image, const QString& prefix = QStringLiteral("Screenshot")) {
    const QString path = uniquePath(prefix);
    QSaveFile file(path);
    if (image.isNull() || path.isEmpty() || !file.open(QIODevice::WriteOnly) || !image.save(&file, "PNG") || !file.commit()) return {};
    return path;
}
// The monitors the full-screen capture covers for the current option.
inline QList<QScreen*> targetScreens() {
    const auto all = QGuiApplication::screens();
    QScreen* primary = QGuiApplication::primaryScreen();
    const int mode = display();
    if (mode == DisplayBoth || all.size() < 2 || !primary) return all;
    if (mode == DisplayFirst) return {primary};
    for (auto* screen : all) if (screen != primary) return {screen};
    return {primary};
}
// One monitor as is, several monitors composed at their desktop positions.
inline QImage grabScreens() {
    const auto screens = targetScreens();
    if (screens.isEmpty()) return {};
    if (screens.size() == 1) return screens.first()->grabWindow(0).toImage();
    QRect bounds;
    qreal scale = 1.0;
    for (auto* screen : screens) { bounds = bounds.united(screen->geometry()); scale = qMax(scale, screen->devicePixelRatio()); }
    QImage image(QSize(qCeil(bounds.width() * scale), qCeil(bounds.height() * scale)), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    QPainter painter(&image);
    for (auto* screen : screens) {
        const QPixmap pixmap = screen->grabWindow(0);
        const QRect geometry = screen->geometry().translated(-bounds.topLeft());
        painter.drawPixmap(QRectF(geometry.x() * scale, geometry.y() * scale, geometry.width() * scale, geometry.height() * scale),
                           pixmap, QRectF(pixmap.rect()));
    }
    return image;
}
}
