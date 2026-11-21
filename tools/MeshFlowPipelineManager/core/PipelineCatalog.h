#pragma once
#include <QList>
#include <QString>
#include <QStringList>

namespace MeshFlow {
enum class ModuleStatus { Ready, NotConnected };

// Static description of every MeshFlow section and pipeline stage. Only Package
// Builder is a working module in v0.1; the others describe what is planned and are
// shown as "Not Connected" placeholders — no simulated automation.
struct ModuleInfo {
    QString id;          // page id, e.g. "blender"
    QString title;
    QString section;     // "Workspace" | "Pipeline" | "System" | "" (dashboard-only stage)
    QString icon;        // UI icon key
    ModuleStatus status=ModuleStatus::NotConnected;
    QString summary;
    QStringList planned; // future capabilities
    QString toolModule;  // ToolDescriptor::module of its tools, if any
};

namespace Pipeline {
const QList<ModuleInfo>& modules();
const ModuleInfo* find(const QString& id);
// The Dashboard chain: Prompt Modifier -> 3D Generation -> Blender -> Unreal -> Package Builder -> Media Gallery -> Marketplace.
QStringList chain();
QStringList sections();
QList<ModuleInfo> inSection(const QString& section);
QString statusText(ModuleStatus status);
}
}
