#pragma once
#include "PathPolicy.h"
#include "ToolRegistry.h"
#include <QObject>
#include <QSet>
#include <QThreadPool>
#include <memory>

namespace MeshFlow {
// One asynchronous tool invocation. Lives in the GUI thread; all of its signals are
// emitted there. It deletes itself after finished().
class ToolCall final : public QObject {
    Q_OBJECT
public:
    QString toolId() const {return m_toolId;}
    Caller caller() const {return m_caller;}
    QJsonObject arguments() const {return m_arguments;}
    void cancel() {m_cancel->store(true);}
    bool isCancelRequested() const {return m_cancel->load();}
signals:
    // A worker thread took the call (until then it waits in the queue).
    void started();
    void progress(const MeshFlow::ToolProgress& progress);
    void logMessage(MeshFlow::LogLevel level,const QString& message);
    void finished(const MeshFlow::ToolResult& result);
private:
    friend class ToolDispatcher;
    ToolCall(QString toolId,Caller caller):m_toolId(std::move(toolId)),m_caller(caller){}
    QString m_toolId;
    Caller m_caller;
    QJsonObject m_arguments;
    std::shared_ptr<std::atomic_bool> m_cancel=std::make_shared<std::atomic_bool>(false);
};

// Single entry point for running tools. The UI pages, the AI Assistant panel and the
// MCP adapter all go through here, so they share one business-logic path and one
// set of checks (availability, agent path policy, agent confirmation rule).
class ToolDispatcher final : public QObject {
    Q_OBJECT
public:
    ToolDispatcher(const ToolRegistry& registry,PathPolicy& policy,QObject* parent=nullptr);
    ~ToolDispatcher() override;
    const ToolRegistry& registry() const {return m_registry;}
    PathPolicy& pathPolicy() {return m_policy;}
    // Agent control mode: agent calls of tools that need confirmation run without a dialog
    // (except alwaysAsk tools, which still need CallOptions::approved).
    void setAgentAutoApprove(bool on) {m_agentAutoApprove=on;}
    bool agentAutoApprove() const {return m_agentAutoApprove;}
    // Empty when the call is allowed, otherwise the reason it is refused.
    QString checkCall(const QString& toolId,const QJsonObject& arguments,Caller caller,const CallOptions& options={}) const;
    // Runs in the calling thread (tests, future agent adapters that already run off the GUI thread).
    ToolResult invokeSync(const QString& toolId,const QJsonObject& arguments,Caller caller,ToolContext* context=nullptr,const CallOptions& options={}) const;
    // Runs on the dispatcher's worker pool. Never returns null; a refused call finishes with an error.
    ToolCall* invokeAsync(const QString& toolId,const QJsonObject& arguments,Caller caller,const CallOptions& options={});
    bool hasActiveCalls() const {return !m_active.isEmpty();}
    int maxConcurrentCalls() const {return m_pool.maxThreadCount();}
    void cancelAll();
    // Emergency stop: while halted, agents may only read; the owner releases it.
    void setHalted(bool halted);
    bool halted() const {return m_halted;}
    QList<QJsonObject> activeArguments() const;
    bool waitForIdle(int msecs=-1);
signals:
    void callStarted(MeshFlow::ToolCall* call);
    void callFinished(const QString& toolId,const MeshFlow::ToolResult& result);
    void haltedChanged(bool halted);
private:
    const ToolRegistry& m_registry;
    PathPolicy& m_policy;
    QThreadPool m_pool;
    QSet<ToolCall*> m_active;
    bool m_agentAutoApprove=false;
    std::atomic_bool m_halted=false;
};
}
Q_DECLARE_METATYPE(MeshFlow::ToolProgress)
Q_DECLARE_METATYPE(MeshFlow::ToolResult)
Q_DECLARE_METATYPE(MeshFlow::LogLevel)
