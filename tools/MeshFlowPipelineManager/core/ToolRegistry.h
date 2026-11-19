#pragma once
#include "ToolTypes.h"
#include <QList>
#include <QMap>
#include <optional>

namespace MeshFlow {
// Catalogue of every operation MeshFlow knows about, available or planned.
// Modules register their tools once at start-up; the registry is read-only afterwards
// and therefore safe to read from worker threads.
class ToolRegistry {
public:
    bool registerTool(const ToolDescriptor& descriptor,ToolHandler handler);
    // A planned operation: listed (for UI and agents) but never executable.
    bool registerPlanned(const ToolDescriptor& descriptor);
    bool contains(const QString& id) const {return m_tools.contains(id);}
    std::optional<ToolDescriptor> descriptor(const QString& id) const;
    ToolHandler handler(const QString& id) const;
    QList<ToolDescriptor> tools() const;
    QList<ToolDescriptor> toolsOfModule(const QString& module) const;
private:
    struct Entry {ToolDescriptor descriptor;ToolHandler handler;};
    QMap<QString,Entry> m_tools;
};
}
