#include "PlannedTools.h"

namespace MeshFlow {
void registerPlannedTools(ToolRegistry& registry) {
    struct Planned {const char* id;const char* module;const char* title;const char* description;};
    static const Planned planned[]={
        {"generation.queue_concepts","generation","Queue Concepts","Queue approved concepts for image-to-3D providers."},
        {"generation.collect_results","generation","Collect Results","Collect generated meshes into the project's FBX / GLB folders."},
        {"generation.provider_status","generation","Provider Status","Report the image-to-3D providers and their queues."},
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
        d.unavailableReason=QStringLiteral("AI 3D Generation is not connected");
        registry.registerPlanned(d);
    }
}
}
