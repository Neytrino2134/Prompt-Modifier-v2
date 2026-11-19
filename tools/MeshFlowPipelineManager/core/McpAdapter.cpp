#include "McpAdapter.h"
#include <QJsonDocument>

namespace MeshFlow {
QString RegistryMcpAdapter::mcpName(const QString& toolId) {
    QString name=toolId;
    return name.replace('.','_');
}
QString RegistryMcpAdapter::toolIdForMcpName(const QString& name) const {
    for(const auto& tool:m_dispatcher.registry().tools())if(mcpName(tool.id)==name || tool.id==name)return tool.id;
    return {};
}
QJsonObject RegistryMcpAdapter::listTools() const {
    QJsonArray tools;
    for(const auto& tool:m_dispatcher.registry().tools()) {
        if(!tool.available)continue; // planned operations are not offered to agents
        QJsonObject schema=tool.inputSchema.isEmpty()?QJsonObject{{"type","object"}}:tool.inputSchema;
        tools.append(QJsonObject{
            {"name",mcpName(tool.id)},
            {"title",tool.title},
            {"description",tool.description},
            {"inputSchema",schema},
            {"annotations",QJsonObject{{"readOnlyHint",!tool.writesFiles},{"destructiveHint",false}}}});
    }
    return {{"tools",tools}};
}
QJsonObject RegistryMcpAdapter::callTool(const QString& name,const QJsonObject& arguments) {
    const auto toolId=toolIdForMcpName(name);
    const auto result=m_dispatcher.invokeSync(toolId.isEmpty()?name:toolId,arguments,Caller::Agent);
    const QString text=result.ok?QString::fromUtf8(QJsonDocument(result.data).toJson(QJsonDocument::Compact)):result.error;
    return {{"content",QJsonArray{QJsonObject{{"type","text"},{"text",text}}}},
            {"structuredContent",result.data},
            {"isError",!result.ok}};
}
}
