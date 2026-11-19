#include "PlannedTools.h"

namespace MeshFlow {
void registerPlannedTools(ToolRegistry& registry) {
    struct Planned {const char* id;const char* module;const char* title;const char* description;};
    static const Planned planned[]={
        {"unreal.import_assets","unreal","Import Assets","Import FBX / GLB assets into an Unreal project."},
        {"unreal.setup_materials","unreal","Set Up Materials","Create material instances from baked textures."},
        {"unreal.configure_nanite","unreal","Configure Nanite","Enable and tune Nanite on imported meshes."},
    };
    for(const auto& tool:planned) {
        ToolDescriptor d;
        d.id=QString::fromLatin1(tool.id);
        d.module=QString::fromLatin1(tool.module);
        d.title=QString::fromLatin1(tool.title);
        d.description=QString::fromLatin1(tool.description);
        d.inputSchema={{"type","object"}};
        d.writesFiles=true;
        d.requiresConfirmation=true;
        d.unavailableReason=QStringLiteral("Unreal Integration is not connected");
        registry.registerPlanned(d);
    }
}
}
