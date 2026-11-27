#pragma once
#include "core/ToolRegistry.h"

namespace MeshFlow::Cleanup {
// Cleanup tools, none of them needs Blender:
//   cleanup.preview / cleanup.pack      the pack cleanups (module "blender": shown there)
//   service.scan_temp / delete_temp     backup saves in any folder (module "service")
//   service.list_packs / delete_pack             whole pack folders, with a backup
//   service.list_backups / restore_pack / delete_backup
// blenderStore: MeshFlow's Blender job store, to refuse a pack a pipeline works on.
// projectStore and queueFile default to the application's own files.
void registerTools(ToolRegistry& registry,const QString& blenderStore,const QString& projectStore={},const QString& queueFile={});
void registerTools(ToolRegistry& registry);
}
