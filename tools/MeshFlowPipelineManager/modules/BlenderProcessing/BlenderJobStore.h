#pragma once
#include "RetopoBridge.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <optional>

namespace MeshFlow::Blender {
// One pipeline.start run as MeshFlow remembers it. The job id is chosen by MeshFlow
// and is also the bridge request id, so it survives a MeshFlow restart unchanged.
struct JobRecord {
    QString jobId;
    QString action=QStringLiteral("pipeline.start");
    QString sessionDir;
    qint64 pid=0;
    QString sourceDir;
    QString assetName;
    QString importFormat=QStringLiteral("AUTO");
    QString blendPath;
    QJsonObject options;     // Start Phase 2 choices sent with pipeline.start
    double startedAt=0;      // unix seconds
    double finishedAt=0;
    JobState state=JobState::Launching;
    QString error;
    QJsonObject lastStatus;  // last status.json seen
    QJsonObject toJson() const;
    static JobRecord fromJson(const QJsonObject& json);
};

// Durable job history and downstream events in <AppLocalData>/blender:
//   jobs.json      {"active": "<job id>", "jobs": [...]} (newest first, bounded)
//   events.jsonl   one event per line; pipeline.completed / pipeline.failed /
//                  pipeline.interrupted, at most one of each type per job id.
// All methods are safe to call from worker threads (one process-wide lock, files
// written through QSaveFile).
class JobStore {
public:
    explicit JobStore(QString directory=dataDirectory());
    QString directory() const {return m_directory;}
    QString jobsFile() const;
    QString eventsFile() const;

    QList<JobRecord> jobs() const;
    std::optional<JobRecord> job(const QString& jobId) const;
    std::optional<JobRecord> active() const;   // the job MeshFlow is monitoring
    bool save(const JobRecord& record,bool makeActive=false);
    void clearActive(const QString& jobId);
    // The Blender worker MeshFlow last talked to: {"session_dir","pid","blend"}.
    QJsonObject worker() const;
    void setWorker(const QString& sessionDir,qint64 pid,const QString& blend);

    // Appends the event unless one of the same type was already written for the job.
    // Returns true when it was written now.
    bool emitEvent(const QString& type,const JobRecord& record,const QJsonObject& payload);
    bool hasEvent(const QString& type,const QString& jobId) const;
    QList<QJsonObject> events() const;
private:
    QJsonObject readAll() const;
    bool writeAll(const QJsonObject& data) const;
    QString m_directory;
};

// Event payload for a finished pipeline job: blend, source, asset name, report
// folders, successful asset counts. `verification` is reserved for the later quality
// checklist and starts as "pending".
QJsonObject completionPayload(const JobRecord& record);
QString eventTypeFor(JobState state); // pipeline.completed / .failed / .interrupted, empty otherwise
}
