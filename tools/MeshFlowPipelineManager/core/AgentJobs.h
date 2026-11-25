#pragma once
#include "ToolDispatcher.h"
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>

class QLocalSocket;

namespace MeshFlow {
// Agent control of the running MeshFlow: an agent submits a tool call over the local
// channel (MeshFlowIpc "job.submit") and the call runs in this process, through the same
// dispatcher, registry and UI as a button press, but with no dialogs.
//
// Request payload (job.submit):
//   {"jobId":"optional","tool":"market.fill_formats","arguments":{...},
//    "approved":true,"granted_roots":["D:/Art/01_Rocks"]}
// "tool":"meshflow.list_tools" answers the tool list (MCP tools/list shape).
//
// Replies on the same socket, one MeshFlowIpc line each:
//   job.status {"jobId","tool","state":"queued|running|done|failed|cancelled",
//               "progress","current"} (+ "ok","error","data","elapsed_seconds" when terminal)
//   job.log    {"jobId","level","message"}
// Every state is also written atomically to jobsFolder()/<jobId>.json, so an agent that
// lost the socket can still read the outcome. job.cancel {"jobId"} cancels a running job.
class AgentJobs final : public QObject {
    Q_OBJECT
public:
    explicit AgentJobs(ToolDispatcher& dispatcher,QObject* parent=nullptr);
    static QString jobsFolder();
    static QString jobPath(const QString& jobId);
    // Returns the job id. reply may be null (the outcome then only goes to the job file).
    QString submit(const QJsonObject& payload,QLocalSocket* reply);
    bool cancel(const QString& jobId);
    // Message entry point of the channel: job.submit / job.cancel. False for other types.
    bool handle(const QJsonObject& message,QLocalSocket* reply);
signals:
    void jobChanged(const QString& jobId,const QString& tool,const QString& state,const QString& detail);
private:
    struct Job {QString tool;QPointer<QLocalSocket> reply;QPointer<ToolCall> call;QElapsedTimer timer;QJsonArray log;};
    void publish(const QString& jobId,const QJsonObject& status);
    void send(QLocalSocket* socket,const QString& type,const QJsonObject& payload);
    ToolDispatcher& m_dispatcher;
    QHash<QString,Job> m_jobs;
};
}
