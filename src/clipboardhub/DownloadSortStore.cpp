#include "DownloadSortStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace ClipboardHubTool::DownloadSort {
namespace {
QString statePath(const QString& directory) { return QDir(directory).filePath("download-sorter.json"); }
bool samePath(const QString& a, const QString& b) {
#ifdef Q_OS_WIN
    return a.compare(b, Qt::CaseInsensitive) == 0;
#else
    return a == b;
#endif
}
bool sameFile(const QFileInfo& a, const QFileInfo& b) {
    return b.isFile() && !b.isSymLink() && a.size() == b.size() && a.lastModified() == b.lastModified() &&
           (!a.birthTime().isValid() || a.birthTime() == b.birthTime());
}
#ifdef Q_OS_WIN
std::wstring nativePath(const QString& path) {
    auto native = QDir::toNativeSeparators(path);
    if (native.startsWith(R"(\\)")) return (QStringLiteral(R"(\\?\UNC\)") + native.mid(2)).toStdWString();
    return (QStringLiteral(R"(\\?\)") + native).toStdWString();
}
struct FileHandle {
    HANDLE value;
    ~FileHandle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};
#endif
QString diskIdentity(const QFileInfo& file) {
#ifdef Q_OS_WIN
    const FileHandle handle{CreateFileW(nativePath(file.absoluteFilePath()).c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    BY_HANDLE_FILE_INFORMATION info{};
    if (handle.value != INVALID_HANDLE_VALUE && GetFileInformationByHandle(handle.value, &info))
        return QStringLiteral("%1:%2:%3").arg(info.dwVolumeSerialNumber).arg(info.nFileIndexHigh).arg(info.nFileIndexLow);
#else
    Q_UNUSED(file);
#endif
    return {};
}
}

QString storageDirectory() {
    const auto locations = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    return QDir(locations.value(0)).filePath("PromptModifier2/ClipboardHub");
}

QString formatFor(const QFileInfo& file) {
    static const QSet<QString> partial{"crdownload", "part", "partial", "download", "filepart", "opdownload", "tmp"};
    const auto suffix = file.suffix().toLower();
    if (!file.isFile() || file.isSymLink() || file.isHidden() || file.fileName().startsWith('.') ||
        file.fileName().startsWith("~$") || suffix.isEmpty() || partial.contains(suffix)) return {};
    return suffix;
}

QString destinationFor(const QJsonObject& state, const QString& format, const QJsonObject& rule) {
    const auto value = rule.value("folder").toString();
    return value.isEmpty() ? QDir(state.value("root").toString()).filePath(format.toUpper()) :
           QDir::isAbsolutePath(value) ? QDir::cleanPath(value) : QDir(state.value("root").toString()).filePath(value);
}

bool validDestination(const QString& destination) {
    if (destination.isEmpty()) return true;
    static const QRegularExpression invalid(R"([<>:"/\\|?*\x00-\x1f])");
    static const QRegularExpression reserved(R"(^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$))",
                                             QRegularExpression::CaseInsensitiveOption);
    const auto path = QDir::fromNativeSeparators(destination);
    if (path.contains(QRegularExpression(R"((^|/)\.\.?(/|$))"))) return false;
    if (QDir::isAbsolutePath(path) && !QFileInfo(path).isAbsolute()) return false;
    const auto name = QFileInfo(path).fileName();
    if (QDir::isAbsolutePath(path) && name.isEmpty()) return QDir(path).isRoot();
    return !name.isEmpty() && (QDir::isAbsolutePath(path) || !path.contains('/')) &&
           !invalid.match(name).hasMatch() && !reserved.match(name).hasMatch() &&
           !name.endsWith('.') && !name.endsWith(' ');
}

QJsonObject load(const QString& directory, QString* error) {
    error->clear();
    QFile file(statePath(directory));
    if (!file.exists()) return {{"version", 1}, {"root", "D:/Downloads"}, {"enabled", false}, {"notify", true},
                                {"intensive", false},
                                {"rules", QJsonObject{}}, {"history", QJsonArray{}}};
    if (!file.open(QIODevice::ReadOnly)) {
        *error = file.errorString();
        return {};
    }
    const auto document = QJsonDocument::fromJson(file.readAll());
    if (document.object().value("version").toInt() != 1) {
        *error = "Не удалось прочитать базу сортировщика.";
        return {};
    }
    return document.object();
}

bool save(const QString& directory, const QJsonObject& state, QString* error) {
    const auto bytes = QJsonDocument(state).toJson(QJsonDocument::Compact);
    QSaveFile file(statePath(directory));
    if (!QDir().mkpath(directory) || !file.open(QIODevice::WriteOnly) ||
        file.write(bytes) != bytes.size() || !file.commit()) {
        *error = "Не удалось сохранить базу сортировщика. " + file.errorString();
        return false;
    }
    return true;
}

void appendOperation(QJsonObject& state, const QString& action, const QString& source,
                     const QString& target, const QString& error) {
    const QJsonObject entry{{"action", action}, {"from", source}, {"to", target}, {"error", error},
                            {"date", QDateTime::currentDateTime().toString(Qt::ISODateWithMs)}};
    auto history = state.value("history").toArray();
    history.prepend(entry);
    while (history.size() > 500) history.removeLast();
    state["history"] = history;
}

void recordMove(QJsonObject& state, const QString& action, const QString& source, const QString& target) {
    const QFileInfo moved(target);
    state["last"] = QJsonObject{{"path", target}, {"size", moved.size()},
        {"modified", moved.lastModified().toMSecsSinceEpoch()}, {"created", moved.birthTime().toMSecsSinceEpoch()},
        {"identity", diskIdentity(moved)}};
    appendOperation(state, action, source, target);
}

bool matchesLast(const QJsonObject& last, const QFileInfo& current) {
    const auto identity = last.value("identity").toString();
    return current.isFile() && !current.isSymLink() && samePath(current.absoluteFilePath(), last.value("path").toString()) &&
           current.size() == last.value("size").toInteger(-1) &&
           current.lastModified().toMSecsSinceEpoch() == last.value("modified").toInteger(-1) &&
           current.birthTime().toMSecsSinceEpoch() == last.value("created").toInteger(-1) &&
           (identity.isEmpty() || identity == diskIdentity(current));
}

QString moveFile(const QFileInfo& expected, const QString& folder, QString* error, bool* busy) {
    error->clear();
    if (busy) *busy = false;
    const auto source = expected.absoluteFilePath();
    if (!QFileInfo(folder).isDir() || samePath(expected.absoluteDir().canonicalPath(), QDir(folder).canonicalPath())) {
        *error = "Выберите другой доступный каталог.";
        return {};
    }
#ifdef Q_OS_WIN
    const auto nativeSource = nativePath(source);
    const FileHandle guard{CreateFileW(nativeSource.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                       nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    if (guard.value == INVALID_HANDLE_VALUE) {
        const auto code = GetLastError();
        if (busy) *busy = code == ERROR_SHARING_VIOLATION || code == ERROR_LOCK_VIOLATION;
        *error = QString("Файл занят или недоступен (Windows %1).").arg(code);
        return {};
    }
#endif
    if (!sameFile(expected, QFileInfo(source))) {
        *error = "Файл изменился или исчез.";
        return {};
    }
    const QDir destination(folder);
    const auto suffix = expected.suffix();
    for (int i = 0; i < 10000; ++i) {
        const auto name = i == 0 ? expected.fileName() : QStringLiteral("%1 (%2)%3")
            .arg(expected.completeBaseName()).arg(i + 1).arg(suffix.isEmpty() ? QString() : "." + suffix);
        const auto target = destination.absoluteFilePath(name);
        const QFileInfo existing(target);
        if (existing.exists() || existing.isSymLink()) continue;
#ifdef Q_OS_WIN
        const auto nativeTarget = nativePath(target);
        if (MoveFileExW(nativeSource.c_str(), nativeTarget.c_str(), 0)) return target;
        const auto code = GetLastError();
        if (code == ERROR_ALREADY_EXISTS || code == ERROR_FILE_EXISTS) continue;
        if (code != ERROR_NOT_SAME_DEVICE) {
            if (busy) *busy = code == ERROR_SHARING_VIOLATION || code == ERROR_LOCK_VIOLATION;
            *error = QString("Перемещение не удалось (Windows %1).").arg(code);
            return {};
        }
        // Copy off the final path and publish only after the entire file is written.
        QTemporaryDir staging(destination.filePath(".pm-sort-XXXXXX"));
        if (!staging.isValid()) {
            *error = "Не удалось создать временную папку на целевом диске.";
            return {};
        }
        const auto stagedPath = nativePath(staging.filePath("file"));
        // Win32 copy preserves attributes and alternate data streams on NTFS.
        if (!CopyFileW(nativeSource.c_str(), stagedPath.c_str(), TRUE)) {
            *error = QString("Не удалось скопировать файл на целевой диск (Windows %1).").arg(GetLastError());
            return {};
        }
        if (!sameFile(expected, QFileInfo(source))) {
            *error = "Исходный файл изменился во время копирования.";
            return {};
        }
        if (!MoveFileExW(stagedPath.c_str(), nativeTarget.c_str(), MOVEFILE_WRITE_THROUGH)) {
            const auto publishError = GetLastError();
            if (publishError == ERROR_ALREADY_EXISTS || publishError == ERROR_FILE_EXISTS) continue;
            *error = QString("Не удалось завершить перенос (Windows %1).").arg(publishError);
            return {};
        }
        if (DeleteFileW(nativeSource.c_str())) return target;
        *error = DeleteFileW(nativeTarget.c_str()) ? QString("Не удалось удалить исходник. Перенос отменён.")
                                                   : QString("Не удалось удалить исходник. Копия сохранена: %1").arg(target);
        return {};
#else
        QFile file(source);
        if (file.rename(target)) return target;
        if (QFileInfo::exists(target)) continue;
        *error = file.errorString();
        return {};
#endif
    }
    *error = "Слишком много файлов с одинаковым именем.";
    return {};
}

QString moveLast(const QString& directory, const QString& folder, QString* error) {
    if (!QFileInfo(folder).isAbsolute() || !QFileInfo(folder).isDir()) {
        *error = "Папка недоступна.";
        return {};
    }
    QLockFile lock(QDir(directory).filePath("download-sorter.lock"));
    if (!QDir().mkpath(directory) || !lock.tryLock(3000)) {
        *error = "Сортировщик занят. Повторите попытку позже.";
        return {};
    }
    auto state = load(directory, error);
    if (!error->isEmpty()) return {};
    const auto last = state.value("last").toObject();
    const QFileInfo current(last.value("path").toString());
    if (!matchesLast(last, current)) {
        *error = "Последний отсортированный файл отсутствует или изменился.";
        return {};
    }
    if (!save(directory, state, error)) return {};
    const auto target = moveFile(current, folder, error);
    if (target.isEmpty()) return {};
    recordMove(state, "explorer", current.absoluteFilePath(), target);
    auto excluded = state.value("excluded").toObject();
    excluded.remove(current.absoluteFilePath().toCaseFolded());
    if (samePath(QDir(state.value("root").toString()).canonicalPath(), QDir(folder).canonicalPath()))
        excluded.insert(target.toCaseFolded(), state.value("last"));
    state["excluded"] = excluded;
    if (!save(directory, state, error)) {
        if (QFile::rename(target, current.absoluteFilePath())) return {};
        *error += " Файл находится в " + target;
        return {};
    }
    return target;
}
}
