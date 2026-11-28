#pragma once
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

// Shared vocabulary of the tool layer. Every pipeline operation — whether the UI
// presses a button or a future AI agent asks for it — is a registered tool that
// takes JSON arguments and returns JSON data:
//
//   UI page / AI Assistant / external agent (MCP adapter)
//        -> ToolDispatcher (caller policy, path policy, threading, cancel)
//        -> ToolRegistry  (descriptor + handler)
//        -> pipeline module code (Package Builder, later Blender / Unreal bridges)
//        -> external applications
namespace MeshFlow {

enum class Caller { Ui, Agent, Test };
enum class LogLevel { Info, Warning, Error };

struct ToolDescriptor {
    QString id;            // "package.build_archives"
    QString module;        // "package_builder"
    QString title;
    QString description;
    QJsonObject inputSchema;     // JSON Schema of the arguments (MCP-compatible)
    QStringList pathArguments;   // argument keys holding paths (checked by PathPolicy)
    bool available=true;
    QString unavailableReason;
    bool writesFiles=false;      // creates or replaces files on disk
    bool requiresConfirmation=false; // the UI asks before it runs; agents need approval (see CallOptions)
    bool alwaysAsk=false;            // even in agent control mode an agent must pass approved=true (Submit for review)
};

// How an agent call is authorized. UI calls ignore it.
struct CallOptions {
    bool approved=false;        // the user approved this operation for the agent
    QStringList grantedRoots;   // extra folders the agent may touch in this call only
};

struct ToolProgress {
    double overall=0;          // 0..1
    QString current;           // e.g. current archive name
    qint64 filesDone=0, filesTotal=0;
    qint64 bytesDone=0, bytesTotal=0;
    QString tasks;             // the job's task list, one line each; empty when it has none
};

struct ToolResult {
    bool ok=false;
    bool cancelled=false;
    QString error;
    QJsonObject data;
    static ToolResult success(QJsonObject data){ToolResult r;r.ok=true;r.data=std::move(data);return r;}
    static ToolResult failure(QString error,QJsonObject data={}){ToolResult r;r.error=std::move(error);r.data=std::move(data);return r;}
    static ToolResult cancel(QJsonObject data={}){ToolResult r;r.cancelled=true;r.error=QStringLiteral("Cancelled");r.data=std::move(data);return r;}
};

// Passed to a running tool. Callbacks may be invoked from the worker thread.
class ToolContext {
public:
    std::function<void(const ToolProgress&)> onProgress;
    std::function<void(LogLevel,const QString&)> onLog;
    const std::atomic_bool* cancelFlag=nullptr;
    bool isCancelled() const {return cancelFlag && cancelFlag->load();}
    void progress(const ToolProgress& p) const {if(onProgress)onProgress(p);}
    void log(LogLevel level,const QString& message) const {if(onLog)onLog(level,message);}
    void info(const QString& m) const {log(LogLevel::Info,m);}
    void warning(const QString& m) const {log(LogLevel::Warning,m);}
    void error(const QString& m) const {log(LogLevel::Error,m);}
};

using ToolHandler=std::function<ToolResult(const QJsonObject& arguments,ToolContext& context)>;

inline QString toString(LogLevel level) {
    switch(level){case LogLevel::Warning:return QStringLiteral("warning");case LogLevel::Error:return QStringLiteral("error");default:return QStringLiteral("info");}
}
}
