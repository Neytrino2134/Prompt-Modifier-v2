#include "AgentJobs.h"
#include "McpAdapter.h"
#include "meshflow/MeshFlowIpc.h"
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

namespace MeshFlow {
namespace {
QString stateName(const ToolResult& result) {
    return result.ok?QStringLiteral("done"):result.cancelled?QStringLiteral("cancelled"):QStringLiteral("failed");
}
}
AgentJobs::AgentJobs(ToolDispatcher& dispatcher,QObject* parent):QObject(parent),m_dispatcher(dispatcher) {}

QString AgentJobs::jobsFolder() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("AgentJobs"));
}
QString AgentJobs::jobPath(const QString& jobId) {return QDir(jobsFolder()).filePath(jobId+QStringLiteral(".json"));}

void AgentJobs::send(QLocalSocket* socket,const QString& type,const QJsonObject& payload) {
    if(!socket || socket->state()!=QLocalSocket::ConnectedState)return;
    socket->write(MeshFlowIpc::encode(type,payload));
    socket->flush();
}
void AgentJobs::publish(const QString& jobId,const QJsonObject& status) {
    QDir().mkpath(jobsFolder());
    QJsonObject record=status;
    if(m_jobs.contains(jobId))record.insert("log",m_jobs.value(jobId).log);
    QSaveFile file(jobPath(jobId));
    if(file.open(QIODevice::WriteOnly)) {file.write(QJsonDocument(record).toJson(QJsonDocument::Indented));file.commit();}
    if(m_jobs.contains(jobId))send(m_jobs.value(jobId).reply,MeshFlowIpc::TypeJobStatus,status);
}

bool AgentJobs::handle(const QJsonObject& message,QLocalSocket* reply) {
    const auto type=message.value("type").toString();
    const auto payload=message.value("payload").toObject();
    if(type==MeshFlowIpc::TypeJobSubmit) {submit(payload,reply);return true;}
    if(type==QLatin1String("job.cancel")) {
        const auto id=payload.value("jobId").toString();
        send(reply,MeshFlowIpc::TypeJobStatus,{{"jobId",id},{"cancelRequested",cancel(id)}});
        return true;
    }
    return false;
}

QString AgentJobs::submit(const QJsonObject& payload,QLocalSocket* reply) {
    QString jobId=payload.value("jobId").toString();
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9_.-]{1,80}$"));
    if(!safe.match(jobId).hasMatch() || m_jobs.contains(jobId))jobId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto tool=payload.value("tool").toString();
    Job job;job.tool=tool;job.reply=reply;job.timer.start();
    m_jobs.insert(jobId,job);
    const auto terminal=[this,jobId,tool](const ToolResult& result) {
        auto& entry=m_jobs[jobId];
        const QJsonObject status{{"jobId",jobId},{"tool",tool},{"state",stateName(result)},{"ok",result.ok},
                                 {"error",result.error},{"data",result.data},
                                 {"elapsed_seconds",double(entry.timer.elapsed())/1000.0}};
        publish(jobId,status);
        emit jobChanged(jobId,tool,stateName(result),result.ok?QString():result.error);
        m_jobs.remove(jobId);
    };
    if(tool==QLatin1String("meshflow.list_tools")) {
        RegistryMcpAdapter adapter(m_dispatcher);
        terminal(ToolResult::success(adapter.listTools()));
        return jobId;
    }
    CallOptions options;
    options.approved=payload.value("approved").toBool();
    for(const auto& root:payload.value("granted_roots").toArray())options.grantedRoots<<root.toString();
    if(payload.value("authorized_pack_root").isString())options.grantedRoots<<payload.value("authorized_pack_root").toString();
    publish(jobId,{{"jobId",jobId},{"tool",tool},{"state","queued"}});
    emit jobChanged(jobId,tool,QStringLiteral("queued"),{});
    auto* call=m_dispatcher.invokeAsync(tool,payload.value("arguments").toObject(),Caller::Agent,options);
    m_jobs[jobId].call=call;
    connect(call,&ToolCall::progress,this,[this,jobId,tool](const ToolProgress& p) {
        QJsonObject status{{"jobId",jobId},{"tool",tool},{"state","running"},{"progress",p.overall},{"current",p.current}};
        if(!p.tasks.isEmpty())status.insert("tasks",p.tasks);
        publish(jobId,status);
    });
    connect(call,&ToolCall::logMessage,this,[this,jobId](LogLevel level,const QString& message) {
        if(!m_jobs.contains(jobId))return;
        auto& entry=m_jobs[jobId];
        entry.log.append(QJsonObject{{"level",toString(level)},{"message",message}});
        while(entry.log.size()>200)entry.log.removeFirst();
        send(entry.reply,QStringLiteral("job.log"),{{"jobId",jobId},{"level",toString(level)},{"message",message}});
    });
    connect(call,&ToolCall::finished,this,terminal);
    return jobId;
}

bool AgentJobs::cancel(const QString& jobId) {
    if(!m_jobs.contains(jobId) || !m_jobs.value(jobId).call)return false;
    m_jobs.value(jobId).call->cancel();
    return true;
}
}
