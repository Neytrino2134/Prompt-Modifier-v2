#include "PlannedTools.h"

namespace MeshFlow {
void registerPlannedTools(ToolRegistry& registry) {
    struct Planned {const char* id;const char* module;const char* title;const char* description;};
    static const Planned planned[]={
        {"library.index_assets","asset_library","Index Assets","Index the meshes, textures and archives of all projects."},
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
        d.unavailableReason=QStringLiteral("The Asset Library is not connected");
        registry.registerPlanned(d);
    }
}
}
