#include "DownloadSorter.h"
#include "DownloadSortStore.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileSystemWatcher>
#include <QHash>
#include <QLockFile>
#include <QSet>
#include <QTimer>

namespace ClipboardHubTool {
namespace {
constexpr int PollMs = 1800;
constexpr int StableMs = 3500;
constexpr int IntensiveStableMs = 150;
constexpr int WatchBatchMs = 45;
constexpr int WatchFallbackMs = 15000;
constexpr int RetryMs = 12000;
constexpr int ManualWaitMs = 60000;
constexpr int BatchLimit = 16;

struct Observation {
    qint64 size, modified, created, stableSince, nextTry = 0;
    int busyAttempts = 0;
    bool baseline = false, reported = false;
};

Observation observe(const QFileInfo& file, qint64 now, bool baseline) {
    return {file.size(), file.lastModified().toMSecsSinceEpoch(), file.birthTime().toMSecsSinceEpoch(),
            now, 0, 0, baseline, false};
}

QJsonObject measure(const QJsonObject& state) {
    const auto rules = state.value("rules").toObject();
    QHash<QString, QHash<QString, int>> folders;
    QJsonObject counts;
    for (auto rule = rules.begin(); rule != rules.end(); ++rule) {
        const auto dest = DownloadSort::destinationFor(state, rule.key(), rule.value().toObject());
        if (!folders.contains(dest)) {
            QHash<QString, int> items;
            QDirIterator files(dest, QDir::Files | QDir::NoSymLinks);
            while (files.hasNext()) {
                files.next();
                ++items[files.fileInfo().suffix().toLower()];
            }
            folders.insert(dest, items);
        }
        counts[rule.key()] = folders.value(dest).value(rule.key());
    }
    return counts;
}
}

class DownloadSortWorker final : public QObject {
public:
    DownloadSortWorker(DownloadSorter* owner, QString storage)
        : m_owner(owner), m_storage(std::move(storage)) {}

    void start() {
        m_clock.start();
        m_timer = new QTimer(this);
        m_timer->setInterval(PollMs);
        connect(m_timer, &QTimer::timeout, this, [this] { tick(); });
        m_due = new QTimer(this);
        m_due->setSingleShot(true);
        m_due->setTimerType(Qt::PreciseTimer);
        connect(m_due, &QTimer::timeout, this, [this] { tick(); });
        m_watcher = new QFileSystemWatcher(this);
        connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString& path) {
            if (m_enabled && m_intensive && path == m_root) scheduleSoon(WatchBatchMs);
        });
        m_timer->start();
        tick(true);
    }

    void configure(const QJsonObject& changes) {
        if (changes.contains("root")) {
            const QFileInfo root(changes.value("root").toString());
            if (!root.isAbsolute() || !root.isDir()) return publish({}, "Папка загрузок недоступна.");
        }
        edit([&](QJsonObject& state) {
            if (changes.contains("root")) state["root"] = QFileInfo(changes.value("root").toString()).canonicalFilePath();
            if (changes.contains("enabled")) state["enabled"] = changes.value("enabled").toBool();
            if (changes.contains("notify")) state["notify"] = changes.value("notify").toBool();
            if (changes.contains("intensive")) state["intensive"] = changes.value("intensive").toBool();
        });
    }

    void setRule(const QString& format, const QJsonObject& changes) {
        if (changes.contains("folder") && !DownloadSort::validDestination(changes.value("folder").toString()))
            return publish({}, "Введите имя папки или полный путь к каталогу.");
        edit([&](QJsonObject& state) {
            auto rules = state.value("rules").toObject();
            if (!rules.contains(format)) return;
            auto rule = rules.value(format).toObject();
            if (changes.contains("folder")) rule["folder"] = QDir::fromNativeSeparators(changes.value("folder").toString());
            if (changes.contains("enabled")) rule["enabled"] = changes.value("enabled").toBool();
            rules[format] = rule;
            state["rules"] = rules;
        });
    }

    void resetRules() {
        edit([](QJsonObject& state) {
            auto rules = state.value("rules").toObject();
            for (auto it = rules.begin(); it != rules.end(); ++it)
                it.value() = QJsonObject{{"enabled", true}, {"folder", QString()}};
            state["rules"] = rules;
        });
    }

    void moveLastTo(const QString& folder) {
        QString error, target;
        if (folder.isEmpty()) error = "Откройте папку Проводника, в которую нужно перенести файл.";
        else target = DownloadSort::moveLast(m_storage, folder, &error);
        QMetaObject::invokeMethod(m_owner, [owner = m_owner, target, error] {
            emit owner->movedByExplorer(target, error);
        });
        if (!target.isEmpty()) tick(true);
    }

    void tick(bool refresh = false, bool manual = false) {
        m_due->stop();
        m_nextCheck = 0;
        QString error, lastTarget;
        QJsonObject state;
        int moved = 0;
        {
            QLockFile lock(QDir(m_storage).filePath("download-sorter.lock"));
            if (!QDir().mkpath(m_storage) || !lock.tryLock()) {
                if (refresh) publish({}, "База сортировщика недоступна или занята.");
                if (m_intensive && (m_enabled || !m_manualFiles.isEmpty())) scheduleSoon(350);
                return;
            }
            state = DownloadSort::load(m_storage, &error);
            if (error.isEmpty()) scan(state, refresh, manual, error, lastTarget, moved);
        }
        if (!state.isEmpty()) {
            if (m_enabled || !m_manualFiles.isEmpty()) {
                const int interval = m_enabled && !m_watcher->directories().isEmpty() ? WatchFallbackMs : PollMs;
                if (m_timer->interval() != interval) m_timer->setInterval(interval);
                if (!m_timer->isActive()) m_timer->start();
                if (m_nextCheck) scheduleSoon(int(qMax<qint64>(WatchBatchMs, m_nextCheck - m_clock.elapsed())));
            } else {
                m_timer->stop();
            }
            if (!m_intensive || (!m_enabled && m_manualFiles.isEmpty())) m_due->stop();
        }
        if (moved && state.value("notify").toBool()) {
            QMetaObject::invokeMethod(m_owner, [owner = m_owner, lastTarget, moved] {
                emit owner->moved(lastTarget, moved);
            });
        }
        if (error.isEmpty() && (refresh || m_clock.elapsed() >= m_nextStats)) {
            m_counts = measure(state);
            m_nextStats = m_clock.elapsed() + 9000;
        }
        if (!state.isEmpty()) {
            state["counts"] = m_counts;
            state["pending"] = m_waiting;
            state["manual"] = !m_manualFiles.isEmpty();
            state["in_root"] = m_inRoot;
        }
        publish(state, error, refresh);
    }

private:
    void scheduleSoon(int delay) {
        if (!m_due->isActive() || m_due->remainingTime() > delay) m_due->start(delay);
    }

    void requireCheckAt(qint64 at) {
        if (m_intensive && (!m_nextCheck || at < m_nextCheck)) m_nextCheck = at;
    }

    void watchRoot(const QString& root) {
        const auto current = m_watcher->directories();
        if (!current.isEmpty() && current.constFirst() != root) m_watcher->removePaths(current);
        if (!root.isEmpty() && !current.contains(root)) m_watcher->addPath(root);
    }

    template<class Fn> void edit(Fn apply) {
        QString error;
        {
            QLockFile lock(QDir(m_storage).filePath("download-sorter.lock"));
            if (!QDir().mkpath(m_storage) || !lock.tryLock(1000)) {
                publish({}, "Сортировщик занят. Повторите изменение.");
                return;
            }
            auto state = DownloadSort::load(m_storage, &error);
            if (error.isEmpty()) {
                apply(state);
                DownloadSort::save(m_storage, state, &error);
            }
        }
        if (error.isEmpty()) tick(true);
        else publish({}, error);
    }

    void scan(QJsonObject& state, bool refresh, bool manual, QString& error, QString& lastTarget, int& moved) {
        const auto root = state.value("root").toString();
        const auto enabled = state.value("enabled").toBool();
        const bool baseline = root != m_root || (enabled && !m_enabled);
        if (baseline) {
            m_seen.clear();
            m_manualFiles.clear();
            m_root = root;
        }
        m_enabled = enabled;
        m_intensive = state.value("intensive").toBool();
        if (!enabled || !m_intensive) watchRoot({});
        if (!refresh && !enabled && m_manualFiles.isEmpty()) return;
        const QFileInfo rootInfo(root);
        if (!rootInfo.isAbsolute() || !rootInfo.isDir() || !rootInfo.isReadable()) {
            watchRoot({});
            error = "Папка загрузок недоступна: " + root;
            m_manualFiles.clear();
            if (enabled) {
                // Establish a fresh baseline once the disk reappears.
                m_root.clear();
            }
            return;
        }
        if (enabled && m_intensive) watchRoot(root);
        const auto now = m_clock.elapsed();
        const int stableMs = m_intensive ? IntensiveStableMs : StableMs;
        auto rules = state.value("rules").toObject();
        const auto oldRules = rules;
        auto excluded = state.value("excluded").toObject();
        const auto oldExclusions = excluded;
        QSet<QString> excludedInRoot;
        QSet<QString> present;
        QList<QFileInfo> ready;
        bool historyChanged = false;
        m_inRoot = 0;
        m_waiting = 0;
        if (manual) m_manualUntil = now + ManualWaitMs;
        QDirIterator files(root, QDir::Files | QDir::NoSymLinks);
        while (files.hasNext()) {
            files.next();
            const auto file = files.fileInfo();
            ++m_inRoot;
            const auto format = DownloadSort::formatFor(file);
            if (format.isEmpty()) continue;
            const auto path = file.absoluteFilePath();
            const auto key = path.toCaseFolded();
            const bool excludedFile = excluded.contains(key) && DownloadSort::matchesLast(excluded.value(key).toObject(), file);
            if (excludedFile) excludedInRoot.insert(key);
            present.insert(path);
            if (!rules.contains(format)) rules[format] = QJsonObject{{"enabled", true}, {"folder", QString()}};
            const auto rule = rules.value(format).toObject();
            if (manual && rule.value("enabled").toBool()) m_manualFiles.insert(path);
            const auto observed = observe(file, now, baseline);
            auto found = m_seen.find(path);
            if (found == m_seen.end()) found = m_seen.insert(path, observed);
            else if (found->size != observed.size || found->modified != observed.modified || found->created != observed.created)
                found.value() = observed;
            if (!rule.value("enabled").toBool()) {
                m_manualFiles.remove(path);
                continue;
            }
            const bool requested = m_manualFiles.contains(path);
            if (!requested && (!enabled || found->baseline || excludedFile)) continue;
            const auto eligibleAt = qMax(found->stableSince + stableMs, found->nextTry);
            if (requested && now >= m_manualUntil && now < eligibleAt) {
                m_manualFiles.remove(path);
                if (!found->reported) {
                    DownloadSort::appendOperation(state, "error", path, {}, "Файл не был готов за время ручного сканирования.");
                    found->reported = true;
                    historyChanged = true;
                }
                continue;
            }
            ++m_waiting;
            if (now >= eligibleAt) {
                if (ready.size() < BatchLimit) ready.append(file);
                else requireCheckAt(now + WatchBatchMs);
            } else {
                requireCheckAt(requested ? qMin(eligibleAt, m_manualUntil) : eligibleAt);
            }
        }
        m_manualFiles.intersect(present);
        for (auto it = m_seen.begin(); it != m_seen.end();)
            it = present.contains(it.key()) ? std::next(it) : m_seen.erase(it);
        for (auto it = excluded.begin(); it != excluded.end();)
            it = excludedInRoot.contains(it.key()) ? std::next(it) : excluded.erase(it);
        state["excluded"] = excluded;
        state["rules"] = rules;
        if ((rules != oldRules || excluded != oldExclusions || historyChanged || !ready.isEmpty()) &&
            !DownloadSort::save(m_storage, state, &error))
            return;
        for (const auto& file : ready) {
            const auto path = file.absoluteFilePath();
            const auto format = DownloadSort::formatFor(file);
            const auto folder = DownloadSort::destinationFor(state, format, rules.value(format).toObject());
            const QFileInfo destination(folder);
            QString moveError;
            QString completed;
            bool busy = false;
            const auto configured = rules.value(format).toObject().value("folder").toString();
            if (!QDir::isAbsolutePath(configured) && (destination.isSymLink() || destination.isJunction()))
                moveError = "Целевой каталог является ссылкой. Укажите его полный путь в настройках.";
            else if (!QDir().mkpath(folder)) moveError = "Не удалось создать каталог " + folder;
            else completed = DownloadSort::moveFile(file, destination.absoluteFilePath(), &moveError, &busy);
            auto& observed = m_seen[path];
            if (completed.isEmpty()) {
                int retry = RetryMs;
                if (busy && m_intensive) {
                    retry = 150 << qMin(observed.busyAttempts, 4);
                    if (observed.busyAttempts < 4) ++observed.busyAttempts;
                }
                observed.nextTry = m_clock.elapsed() + retry;
                requireCheckAt(observed.nextTry);
                if (!(busy && m_intensive) && !observed.reported) {
                    DownloadSort::appendOperation(state, "error", path, folder, moveError);
                    if (!DownloadSort::save(m_storage, state, &error)) break;
                    observed.reported = true;
                }
                continue;
            }
            DownloadSort::recordMove(state, "sort", path, completed);
            if (!DownloadSort::save(m_storage, state, &error)) {
                if (!QFile::rename(completed, path)) error += " Файл находится в " + completed;
                break;
            }
            lastTarget = completed;
            ++moved;
            m_counts[format] = m_counts.value(format).toInt() + 1;
            --m_waiting;
            --m_inRoot;
            m_seen.remove(path);
            m_manualFiles.remove(path);
        }
    }

    void publish(const QJsonObject& state, const QString& error, bool force = false) {
        if (!force && state == m_lastState && error == m_lastError) return;
        m_lastState = state;
        m_lastError = error;
        QMetaObject::invokeMethod(m_owner, [owner = m_owner, state, error] {
            emit owner->updated(state, error);
        });
    }

    DownloadSorter* m_owner;
    QString m_storage, m_root, m_lastError;
    QTimer *m_timer = nullptr, *m_due = nullptr;
    QFileSystemWatcher* m_watcher = nullptr;
    QElapsedTimer m_clock;
    QHash<QString, Observation> m_seen;
    QSet<QString> m_manualFiles;
    QJsonObject m_counts, m_lastState;
    qint64 m_manualUntil = 0, m_nextStats = 0, m_nextCheck = 0;
    int m_waiting = 0, m_inRoot = 0;
    bool m_enabled = false, m_intensive = false;
};

DownloadSorter::DownloadSorter(const QString& storage, QObject* parent)
    : QObject(parent), m_worker(new DownloadSortWorker(this, storage)) {
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::started, m_worker, [worker = m_worker] { worker->start(); });
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.start();
}

DownloadSorter::~DownloadSorter() {
    m_thread.quit();
    m_thread.wait();
}
void DownloadSorter::refresh() {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker] { worker->tick(true); });
}
void DownloadSorter::scanAndSort() {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker] { worker->tick(true, true); });
}
void DownloadSorter::moveLastTo(const QString& folder) {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, folder] { worker->moveLastTo(folder); });
}
void DownloadSorter::configure(const QJsonObject& changes) {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, changes] { worker->configure(changes); });
}
void DownloadSorter::setRule(const QString& format, const QJsonObject& changes) {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, format, changes] { worker->setRule(format, changes); });
}
void DownloadSorter::resetRules() {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker] { worker->resetRules(); });
}
}
