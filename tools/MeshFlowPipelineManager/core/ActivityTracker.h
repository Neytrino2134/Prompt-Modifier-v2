#pragma once
#include "ToolTypes.h"
#include <QDateTime>
#include <QElapsedTimer>
#include <QList>
#include <QObject>

namespace MeshFlow {
class ToolCall;
class ToolDispatcher;

enum class ActivityState { Queued, Running, Done, Failed };

// One task as the user sees it: a tool call of the core, or a long job that runs outside
// of it (the Blender pipeline).
struct ActivityEntry {
    QString key;          // unique while running
    QString toolId;       // empty for external jobs
    QString title;
    QString module;       // page that shows the task ("blender", "marketplace", ...)
    QString detail;       // last progress or log line; the error of a failed task
    bool agent=false;
    ActivityState state=ActivityState::Queued;
    int warnings=0;       // of a completed task: it finished, with this many remarks
    double progress=-1;   // 0..1, -1 while unknown
    qint64 durationMs=0;  // of a finished task
    QDateTime finishedAt;
    QElapsedTimer timer;  // started with the task
    qint64 elapsedMs() const {return state==ActivityState::Running && timer.isValid()?timer.elapsed():durationMs;}
};

// What is running, waiting and recently finished. One source for the popup notifications
// and the mini window. Lives in the GUI thread.
class ActivityTracker final : public QObject {
    Q_OBJECT
public:
    static constexpr int kRecentLimit=8;
    // Quick read-only calls (status polls, local reads) are not worth a notification.
    static constexpr qint64 kLongTaskMs=10000;

    // historyFile keeps the recent successful tasks across restarts; empty = memory only.
    explicit ActivityTracker(ToolDispatcher& dispatcher,QString historyFile={},QObject* parent=nullptr);

    QList<ActivityEntry> running() const;       // started tasks, oldest first
    int queuedCount() const;
    QList<ActivityEntry> recentDone() const {return m_recent;} // newest first

    // A job outside of the dispatcher. finishExternal reports only a job that was running,
    // so an old finished job found at startup stays quiet.
    void setExternal(const QString& key,const QString& title,const QString& module,const QString& detail,double progress,qint64 elapsedMs=0);
    void finishExternal(const QString& key,bool ok,const QString& detail,qint64 durationMs);

    // Whether the end of a call is reported (popup, recent list).
    static bool notable(const ToolDescriptor& descriptor,qint64 durationMs);

signals:
    void changed();
    // A task worth telling the user about ended (Done or Failed; never cancelled ones).
    void taskFinished(const MeshFlow::ActivityEntry& entry);

private:
    struct Live {
        ActivityEntry entry;
        const ToolCall* call=nullptr; // identity only; null for external jobs
        qint64 offsetMs=0;
    };
    void track(ToolCall* call);
    Live* find(const ToolCall* call);
    Live* find(const QString& key);
    void report(const ActivityEntry& entry);
    void load();
    void save() const;

    ToolDispatcher& m_dispatcher;
    QString m_historyFile;
    QList<Live> m_live;
    QList<ActivityEntry> m_recent;
    quint64 m_nextKey=1;
};
}
Q_DECLARE_METATYPE(MeshFlow::ActivityEntry)
