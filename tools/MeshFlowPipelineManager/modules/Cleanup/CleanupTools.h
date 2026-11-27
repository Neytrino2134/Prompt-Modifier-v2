#pragma once
#include "core/ToolRegistry.h"

namespace MeshFlow::Cleanup {
// Cleanup tools, none of them needs Blender:
//   cleanup.preview / cleanup.pack      the pack cleanups (module "blender": shown there)
//   service.scan_temp / delete_temp     backup saves in any folder (module "service")
// blenderStore: MeshFlow's Blender job store, to refuse a pack a pipeline works on.
void registerTools(ToolRegistry& registry,const QString& blenderStore);
void registerTools(ToolRegistry& registry);
}
