#pragma once
#include "ToolDispatcher.h"
#include <QJsonArray>

namespace MeshFlow {
// Boundary for a future MCP (Model Context Protocol) transport. v0.1 has no MCP
// server and no AI API: this only fixes the shape. A transport (stdio / socket) would
// own an IMcpAdapter and forward "tools/list" and "tools/call" requests to it.
class IMcpAdapter {
public:
    virtual ~IMcpAdapter()=default;
    // MCP "tools/list" result: {"tools":[{name,description,inputSchema,annotations}]}
    virtual QJsonObject listTools() const=0;
    // MCP "tools/call" result: {"content":[{"type":"text","text":...}],"structuredContent":{...},"isError":bool}
    virtual QJsonObject callTool(const QString& name,const QJsonObject& arguments)=0;
};

// Maps the tool registry onto MCP. Calls run as Caller::Agent, so they are subject to
// the dispatcher's path policy and confirmation rule — the agent gets no other access
// to the file system. MCP tool names may not contain dots: "package.scan_project"
// is exposed as "package_scan_project".
class RegistryMcpAdapter final : public IMcpAdapter {
public:
    explicit RegistryMcpAdapter(ToolDispatcher& dispatcher):m_dispatcher(dispatcher){}
    QJsonObject listTools() const override;
    QJsonObject callTool(const QString& name,const QJsonObject& arguments) override;
    static QString mcpName(const QString& toolId);
    QString toolIdForMcpName(const QString& name) const;
private:
    ToolDispatcher& m_dispatcher;
};
}
