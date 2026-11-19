#pragma once
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <filesystem>

namespace MeshFlow {
// Native path that survives the Windows MAX_PATH limit: absolute, backslashes and the
// \\?\ (or \\?\UNC\) prefix. Used for calls that bypass Qt (minizip, std::filesystem);
// Qt's own file classes already extend long paths internally.
inline QString longNativePath(const QString& path) {
    QString native=QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
#ifdef Q_OS_WIN
    if(native.startsWith(QLatin1String("\\\\?\\")))return native;
    if(native.startsWith(QLatin1String("\\\\")))return QStringLiteral("\\\\?\\UNC\\")+native.mid(2);
    return QStringLiteral("\\\\?\\")+native;
#else
    return native;
#endif
}
inline std::filesystem::path fsPath(const QString& path) {
#ifdef Q_OS_WIN
    return std::filesystem::path(longNativePath(path).toStdWString());
#else
    return std::filesystem::path(path.toStdString());
#endif
}
}
