#pragma once
#include "NotificationEvents.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace Services::StoragePaths {
enum class Category { Images, Projects, Canvas, Zip, Models, Screenshots, Icons };
inline QString folderName(Category category) {
    switch (category) {
    case Category::Images: return "Images";
    case Category::Projects: return "Projects";
    case Category::Canvas: return "Canvas";
    case Category::Zip: return "ZIP";
    case Category::Models: return "3D Models";
    case Category::Screenshots: return "Screenshots";
    case Category::Icons: return "Icons";
    }
    return {};
}
inline QString defaultRoot() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath("PromptModifier2");
}
inline QString root() {
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "PromptModifier2", "PromptModifierApp");
    QString path = settings.value("storage/root_directory", settings.value("download_path")).toString().trimmed();
    if (path.isEmpty() || QDir::cleanPath(path) == QDir::homePath()+"/PromptModifier2/Outputs") path = defaultRoot();
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}
inline QString directory(Category category) {
    const QString path = QDir(root()).filePath(folderName(category));
    return QDir().mkpath(path) ? path : QString();
}
inline bool prepareRoot(const QString& path, QString* error = nullptr) {
    if (path.trimmed().isEmpty() || !QDir::isAbsolutePath(path)) {
        if (error) *error = "Choose an absolute storage folder.";
        return false;
    }
    for (auto category : {Category::Images,Category::Projects,Category::Canvas,Category::Zip,Category::Models,Category::Screenshots,Category::Icons}) {
        const QString dir = QDir(path).filePath(folderName(category));
        if (!QDir().mkpath(dir)) { if(error)*error="Cannot create storage folder: "+dir; return false; }
        QSaveFile probe(QDir(dir).filePath(".write-check"));
        if (!probe.open(QIODevice::WriteOnly)) { if(error)*error="Cannot write to storage folder: "+dir; return false; }
        probe.cancelWriting();
    }
    return true;
}
inline QString uniquePath(Category category, QString name) {
    const auto dir = directory(category);
    if (dir.isEmpty()) return {};
    name = QFileInfo(QDir::fromNativeSeparators(name)).fileName();
    name.replace(QRegularExpression(R"([<>:"/\\|?*\x00-\x1f])"), "_");
    while (name.endsWith('.') || name.endsWith(' ')) name.chop(1);
    if (name.isEmpty()) name = "file";
    const QFileInfo info(name);
    const auto suffix = info.suffix().isEmpty() ? QString() : "."+info.suffix();
    auto path = QDir(dir).filePath(name);
    for (int i=1; QFileInfo::exists(path); ++i)
        path = QDir(dir).filePath(info.completeBaseName()+QString("_%1").arg(i)+suffix);
    return path;
}
// "<Prefix>_yyyy-MM-dd_HH-mm-ss.<ext>": the prefix is the node the image came from, "Screenshot" for screenshots.
inline QString stampedName(QString prefix, const QString& suffix) {
    prefix.replace(QRegularExpression(R"([^\w\-]+)"), "_");
    while (prefix.startsWith('_')) prefix.remove(0, 1);
    while (prefix.endsWith('_')) prefix.chop(1);
    if (prefix.isEmpty()) prefix = "Image";
    return prefix + "_" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss") + (suffix.isEmpty() ? QString() : "." + suffix);
}
// Keep downloaded originals byte-for-byte; never replace a previous export.
// A non-empty `prefix` renames the copy to "<prefix>_<date>_<time>.<ext>" (bytes unchanged).
inline QString copyFile(const QString& sourcePath, Category category, QString* error = nullptr, const QString& prefix = {}) {
    const auto target = uniquePath(category, prefix.isEmpty() ? QFileInfo(sourcePath).fileName()
                                                              : stampedName(prefix, QFileInfo(sourcePath).suffix()));
    QFile source(sourcePath); QSaveFile output(target);
    if (target.isEmpty() || !source.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) {
        if(error)*error="Cannot open source or storage folder: "+sourcePath;
        return {};
    }
    while (!source.atEnd()) {
        const auto bytes = source.read(1024*1024);
        if (source.error()!=QFileDevice::NoError || output.write(bytes)!=bytes.size()) {
            if(error)*error="Cannot copy file: "+sourcePath; return {};
        }
    }
    if (!output.commit()) { if(error)*error=output.errorString(); return {}; }
    Notifications::fileSaved(target, "Файл успешно скачан");
    return target;
}
inline QString saveImage(const QImage& image, Category category, const QString& name, QString* error = nullptr, const QString& prefix = {}) {
    const auto target = uniquePath(category, prefix.isEmpty() ? name : stampedName(prefix, "png"));
    QSaveFile output(target);
    if (target.isEmpty() || image.isNull() || !output.open(QIODevice::WriteOnly) ||
        !image.save(&output,"PNG") || !output.commit()) {
        if(error)*error="Cannot save image to storage folder: "+target; return {};
    }
    Notifications::fileSaved(target, category==Category::Screenshots ? "Скриншот сохранён" : "Изображение сохранено");
    return target;
}
}
