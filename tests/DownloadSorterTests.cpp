#include "clipboardhub/DownloadSorter.h"
#include "clipboardhub/DownloadSortStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace ClipboardHubTool;

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
bool waitFor(auto condition, int timeout = 12000) {
    QElapsedTimer elapsed;
    elapsed.start();
    do {
        QCoreApplication::processEvents();
        if (condition()) return true;
        QThread::msleep(20);
    } while (elapsed.elapsed() < timeout);
    return false;
}
void write(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    require(file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write(bytes) == bytes.size(), "fixture write");
}
QByteArray read(const QString& path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "fixture read");
    return file.readAll();
}
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir sandbox;
        require(sandbox.isValid(), "fixture folder");
        const auto storage = sandbox.filePath("db");
        const QDir root(sandbox.filePath("Downloads")), picked(sandbox.filePath("Target"));
        require(QDir().mkpath(root.filePath("PNG")) && QDir().mkpath(picked.absolutePath()), "fixture layout");
        write(root.filePath("cat.PNG"), "new");
        write(root.filePath("PNG/cat.PNG"), "existing");
        write(root.filePath("archive.zip"), "disabled");
        write(root.filePath("model.glb.crdownload"), "unfinished");
        write(root.filePath("readme"), "extensionless");
        QString error;
        auto saved = DownloadSort::load(storage, &error);
        require(saved.value("root").toString() == "D:/Downloads" && !saved.value("enabled").toBool() &&
                !saved.value("intensive").toBool(), "defaults");
        saved["root"] = root.absolutePath();
        saved["rules"] = QJsonObject{{"zip", QJsonObject{{"enabled", false}, {"folder", QString()}}}};
        require(DownloadSort::save(storage, saved, &error), "save fixture configuration");

        DownloadSorter sorter(storage);
        QJsonObject snapshot;
        QString workerError;
        QObject::connect(&sorter, &DownloadSorter::updated, &app, [&](const QJsonObject& state, const QString& message) {
            if (!state.isEmpty()) snapshot = state;
            workerError = message;
        });
        sorter.refresh();
        require(waitFor([&] { return snapshot.value("rules").toObject().contains("png"); }), "format discovery");
        require(snapshot.value("in_root").toInt() == 4 && snapshot.value("rules").toObject().size() == 2,
                "partial and extensionless filters");
        require(QFileInfo::exists(root.filePath("cat.PNG")), "disabled startup moved a file");
        sorter.scanAndSort();
        require(waitFor([&] {
            return snapshot.value("history").toArray().size() == 1 && !snapshot.value("manual").toBool();
        }), "manual sort did not finish");
        require(read(root.filePath("PNG/cat.PNG")) == "existing" && read(root.filePath("PNG/cat (2).PNG")) == "new",
                "name collision overwrote data");
        require(QFileInfo::exists(root.filePath("archive.zip")) && !QFileInfo::exists(root.filePath("ZIP")),
                "disabled extension was moved");

        QString target, moveError;
        bool moveReported = false;
        QObject::connect(&sorter, &DownloadSorter::movedByExplorer, &app,
            [&](const QString& path, const QString& message) {
                target = path;
                moveError = message;
                moveReported = true;
            });
        sorter.moveLastTo(picked.absolutePath());
        require(waitFor([&] { return moveReported; }) && moveError.isEmpty(), "Explorer move did not complete");
        require(target == picked.filePath("cat (2).PNG") && read(target) == "new", "move-last did not cut into target");
        require(!QFileInfo::exists(root.filePath("PNG/cat (2).PNG")), "move-last left the original");
        sorter.refresh();
        require(waitFor([&] { return snapshot.value("history").toArray().size() == 2; }), "Explorer history missing");
        require(QFile::remove(target), "remove moved fixture");
        write(target, "replacement");
        require(DownloadSort::moveLast(storage, root.absolutePath(), &error).isEmpty() && read(target) == "replacement",
                "move-last transferred an unrelated replacement");

        write(root.filePath("existing.glb"), "baseline");
        sorter.refresh();
        require(waitFor([&] { return snapshot.value("rules").toObject().contains("glb"); }), "discover GLB");
        sorter.setRule("glb", {{"folder", picked.absolutePath()}});
        sorter.configure({{"enabled", true}});
        require(waitFor([&] { return snapshot.value("enabled").toBool(); }), "automatic mode did not start");
        require(QFile::rename(root.filePath("model.glb.crdownload"), root.filePath("model.glb")), "complete fixture download");
        require(waitFor([&] { return QFileInfo::exists(picked.filePath("model.glb")); }), "complete download was not sorted");
        require(read(picked.filePath("model.glb")) == "unfinished" && QFileInfo::exists(root.filePath("existing.glb")),
                "wrong automatic sorting result");
        require(waitFor([&] { return snapshot.value("counts").toObject().value("glb").toInt() == 1; }),
                "destination statistics are wrong");
        require(workerError.isEmpty(), "unexpected worker error");
        const auto persisted = DownloadSort::load(storage, &workerError);
        require(persisted.value("enabled").toBool() &&
                persisted.value("history").toArray().size() == 3, "settings or history were not persisted");

        sorter.configure({{"intensive", true}});
        require(waitFor([&] { return snapshot.value("intensive").toBool(); }), "intensive mode was not enabled");
        QString notified;
        QObject::connect(&sorter, &DownloadSorter::moved, &app, [&](const QString& path, int) { notified = path; });
        const auto partial = root.filePath("fast.png.crdownload");
        const auto final = root.filePath("fast.png");
        const auto fastTarget = root.filePath("PNG/fast.png");
        write(partial, "browser download fixture");
        require(!waitFor([&] { return !QFileInfo::exists(partial) || QFileInfo::exists(fastTarget); }, 350),
                "temporary browser download was moved");
        QElapsedTimer latency;
        latency.start();
        require(QFile::rename(partial, final), "complete browser fixture");
        require(waitFor([&] { return notified == fastTarget; }, 1500), "intensive mode did not react to the completed download");
        require(read(fastTarget) == "browser download fixture" && !QFileInfo::exists(final), "fast sort corrupted the file");
        std::cout << "Intensive mode detected and moved the completed download in " << latency.elapsed() << " ms.\n";
        require(DownloadSort::load(storage, &workerError).value("intensive").toBool(), "intensive mode was not persisted");
#ifdef Q_OS_WIN
        const auto activeWrite = root.filePath("active.iso");
        write(activeWrite, "writer lock fixture");
        const auto activeNative = QDir::toNativeSeparators(activeWrite).toStdWString();
        const auto activeHandle = CreateFileW(activeNative.c_str(), GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        require(activeHandle != INVALID_HANDLE_VALUE, "cannot hold the intensive download fixture");
        const auto activeTarget = root.filePath("ISO/active.iso");
        const bool movedWhileOpen = waitFor([&] { return QFileInfo::exists(activeTarget); }, 550);
        CloseHandle(activeHandle);
        require(!movedWhileOpen && QFileInfo::exists(activeWrite), "intensive mode moved an active download");
        require(waitFor([&] { return QFileInfo::exists(activeTarget); }, 1800), "intensive mode did not retry a closed file");
        const auto waiting = sandbox.filePath("writing.iso");
        write(waiting, "in progress");
        const auto native = QDir::toNativeSeparators(waiting).toStdWString();
        auto writer = CreateFileW(native.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        require(writer != INVALID_HANDLE_VALUE, "cannot create open-file fixture");
        const auto premature = DownloadSort::moveFile(QFileInfo(waiting), picked.absolutePath(), &error);
        CloseHandle(writer);
        require(premature.isEmpty() && QFileInfo::exists(waiting), "open download moved before its writer closed");
        const auto arguments = app.arguments();
        if (arguments.size() == 2) {
            QTemporaryDir external(QDir(arguments.at(1)).filePath("pm-sort-test-XXXXXX"));
            require(external.isValid(), "cross-volume fixture");
            const auto transfer = DownloadSort::moveFile(QFileInfo(waiting), external.path(), &error);
            require(!transfer.isEmpty() && read(transfer) == "in progress" && !QFileInfo::exists(waiting),
                    "cross-volume cut failed");
        }
#endif
        std::cout << "Download sorting, collisions, per-format settings, history and move-last passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
