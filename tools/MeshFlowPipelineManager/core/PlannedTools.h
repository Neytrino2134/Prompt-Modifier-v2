#pragma once
#include "ToolRegistry.h"

namespace MeshFlow {
// blender.* and unreal.* operations: registered so the UI and agents can see the
// planned surface, but unavailable until the modules are connected.
void registerPlannedTools(ToolRegistry& registry);
}
