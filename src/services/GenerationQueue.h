#pragma once
#include <QObject>
#include <QDateTime>
#include <QVector>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <functional>

namespace Services {
enum class TaskState { Queued, Running, Completed, Failed, Cancelled, Interrupted, Cancelling };
struct GenerationTask {
    QString id, node, model, kind, prompt, output, error, owner, generationToken;
    QString provider, resourceGroup;
    QStringList outputs;
    QJsonArray artifacts;
    QJsonObject requestSnapshot;
    int frame{0};
    QDateTime created, started, finished;
    TaskState state{TaskState::Queued};
};

// GUI-thread scheduler. Work owns its network cancellation; consumers never own replies.
class GenerationQueue : public QObject {
    Q_OBJECT
public:
    using Done = std::function<void(bool, const QString&, const QString&)>;
    using Cancel = std::function<void()>;
    using Work = std::function<Cancel(Done)>;
    static GenerationQueue& instance();
    explicit GenerationQueue(const QString& storagePath, QObject* parent = nullptr);
    QString enqueue(GenerationTask task, Work work, Done consumer = {},bool awaitCancellation=false);
    void recordCompleted(QVector<GenerationTask> tasks);
    bool cancel(const QString& id);
    void setResultDetails(const QString& id,const QStringList& outputs,const QJsonArray& artifacts);
    void clearFinished();
    void clearHistory();
    bool removeHistory(const QString& id);
    void setConcurrency(int limit);
    void setResourceConcurrency(const QString& group,int limit);
    int concurrency() const { return m_limit; }
    const QVector<GenerationTask>& tasks() const { return m_tasks; }
    const QVector<GenerationTask>& history() const { return m_history; }
    static bool terminal(TaskState state);
    static QString stateName(TaskState state);
signals:
    void changed();
    void storageError(const QString& message);
private:
    struct Pending { Work work; Done consumer; Cancel cancel; bool awaitCancellation{false}, startedWork{false}; };
    void pump();
    void complete(const QString& id, bool success, const QString& output, const QString& error);
    void persist();
    void load();
    GenerationTask* find(const QString& id);
    QString m_path;
    QVector<GenerationTask> m_tasks, m_history;
    QHash<QString, Pending> m_pending;
    int m_limit{2};
    QHash<QString,int> m_resourceLimits;
    bool m_scheduled{false};
};
}
