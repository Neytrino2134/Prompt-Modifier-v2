#include "ToolRegistry.h"

namespace MeshFlow {
bool ToolRegistry::registerTool(const ToolDescriptor& descriptor,ToolHandler handler) {
    if(descriptor.id.isEmpty() || m_tools.contains(descriptor.id))return false;
    if(descriptor.available && !handler)return false;
    m_tools.insert(descriptor.id,{descriptor,std::move(handler)});
    return true;
}
bool ToolRegistry::registerPlanned(const ToolDescriptor& descriptor) {
    auto planned=descriptor;
    planned.available=false;
    if(planned.unavailableReason.isEmpty())planned.unavailableReason=QStringLiteral("Module not connected");
    return registerTool(planned,{});
}
std::optional<ToolDescriptor> ToolRegistry::descriptor(const QString& id) const {
    const auto it=m_tools.constFind(id);
    if(it==m_tools.cend())return std::nullopt;
    return it->descriptor;
}
ToolHandler ToolRegistry::handler(const QString& id) const {
    const auto it=m_tools.constFind(id);
    return it==m_tools.cend()?ToolHandler{}:it->handler;
}
QList<ToolDescriptor> ToolRegistry::tools() const {
    QList<ToolDescriptor> result;
    for(const auto& entry:m_tools)result<<entry.descriptor;
    return result;
}
QList<ToolDescriptor> ToolRegistry::toolsOfModule(const QString& module) const {
    QList<ToolDescriptor> result;
    for(const auto& entry:m_tools)if(entry.descriptor.module==module)result<<entry.descriptor;
    return result;
}
}
