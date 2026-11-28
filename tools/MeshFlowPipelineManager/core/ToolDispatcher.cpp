#include "ToolDispatcher.h"
#include <QElapsedTimer>
#include <QMetaObject>
#include <QMutex>
#include <QPointer>
#include <QTimer>

namespace MeshFlow {
ToolDispatcher::ToolDispatcher(const ToolRegistry& registry,PathPolicy& policy,QObject* parent)
    :QObject(parent),m_registry(registry),m_policy(policy) {
    qRegisterMetaType<MeshFlow::ToolProgress>();
    qRegisterMetaType<MeshFlow::ToolResult>();
    qRegisterMetaType<MeshFlow::LogLevel>();
    m_pool.setMaxThreadCount(2);
}
ToolDispatcher::~ToolDispatcher() {
    cancelAll();
    m_pool.waitForDone();
}
QString ToolDispatcher::checkCall(const QString& toolId,const QJsonObject& arguments,Caller caller,const CallOptions& options) const {
    const auto descriptor=m_registry.descriptor(toolId);
    if(!descriptor)return QStringLiteral("Unknown tool: %1").arg(toolId);
    if(!descriptor->available)return QStringLiteral("%1 is not available: %2").arg(toolId,descriptor->unavailableReason);
    if(caller==Caller::Agent) {
        if(m_halted && (descriptor->requiresConfirmation || descriptor->writesFiles))
            return QStringLiteral("Emergency stop is active: %1 is refused until the owner releases it in MeshFlow.").arg(toolId);
        if(descriptor->alwaysAsk && !options.approved)
            return QStringLiteral("%1 needs the user's explicit approval: pass approved=true only after the user asked for it.").arg(toolId);
        if(descriptor->requiresConfirmation && !options.approved && !m_agentAutoApprove)
            return QStringLiteral("%1 changes files and needs the user's approval: enable agent control in MeshFlow or pass approved=true.").arg(toolId);
        // The UI-granted folders plus the roots granted for this call.
        PathPolicy policy;
        for(const auto& root:m_policy.allowedRoots())policy.allow(root);
        for(const auto& root:options.grantedRoots)policy.allow(root);
        if(const auto violation=policy.violation(*descriptor,arguments);!violation.isEmpty())return violation;
    }
    return {};
}
ToolResult ToolDispatcher::invokeSync(const QString& toolId,const QJsonObject& arguments,Caller caller,ToolContext* context,const CallOptions& options) const {
    if(const auto refusal=checkCall(toolId,arguments,caller,options);!refusal.isEmpty())return ToolResult::failure(refusal);
    ToolContext fallback;
    auto handler=m_registry.handler(toolId);
    try {
        return handler(arguments,context?*context:fallback);
    } catch(const std::exception& e) {
        return ToolResult::failure(QStringLiteral("%1 failed: %2").arg(toolId,QString::fromLocal8Bit(e.what())));
    }
}
ToolCall* ToolDispatcher::invokeAsync(const QString& toolId,const QJsonObject& arguments,Caller caller,const CallOptions& options) {
    auto* call=new ToolCall(toolId,caller);
    call->m_arguments=arguments;
    m_active.insert(call);
    connect(call,&ToolCall::finished,this,[this,call,toolId](const ToolResult& result){
        m_active.remove(call);
        emit callFinished(toolId,result);
    });
    emit callStarted(call);
    const auto refusal=checkCall(toolId,arguments,caller,options);
    if(!refusal.isEmpty()) {
        QTimer::singleShot(0,call,[call,refusal]{emit call->finished(ToolResult::failure(refusal));call->deleteLater();});
        return call;
    }
    auto handler=m_registry.handler(toolId);
    auto cancel=call->m_cancel;
    m_pool.start([call,handler,arguments,cancel,toolId]{
        QMetaObject::invokeMethod(call,[call]{emit call->started();},Qt::QueuedConnection);
        // Progress is coalesced to ~30 updates a second; the last one is always delivered.
        auto lastProgress=std::make_shared<QElapsedTimer>();
        ToolContext context;
        context.cancelFlag=cancel.get();
        context.onProgress=[call,lastProgress](const ToolProgress& p){
            const bool final=p.overall>=1.0 || (p.filesTotal>0 && p.filesDone>=p.filesTotal);
            if(lastProgress->isValid() && lastProgress->elapsed()<33 && !final)return;
            lastProgress->start();
            QMetaObject::invokeMethod(call,[call,p]{emit call->progress(p);},Qt::QueuedConnection);
        };
        context.onLog=[call](LogLevel level,const QString& message){
            QMetaObject::invokeMethod(call,[call,level,message]{emit call->logMessage(level,message);},Qt::QueuedConnection);
        };
        ToolResult result;
        try {
            // A call cancelled while it waited for a slot never starts its work.
            result=cancel->load()?ToolResult::cancel():handler(arguments,context);
        } catch(const std::exception& e) {
            result=ToolResult::failure(QStringLiteral("%1 failed: %2").arg(toolId,QString::fromLocal8Bit(e.what())));
        }
        QMetaObject::invokeMethod(call,[call,result]{emit call->finished(result);call->deleteLater();},Qt::QueuedConnection);
    });
    return call;
}
void ToolDispatcher::cancelAll() {for(auto* call:std::as_const(m_active))call->cancel();}
void ToolDispatcher::setHalted(bool halted) {
    if(m_halted.exchange(halted)!=halted)emit haltedChanged(halted);
}
QList<QJsonObject> ToolDispatcher::activeArguments() const {
    QList<QJsonObject> list;
    for(const auto* call:m_active)list<<call->arguments();
    return list;
}
bool ToolDispatcher::waitForIdle(int msecs) {return m_pool.waitForDone(msecs);}
}
