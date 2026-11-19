#pragma once
#include "BlenderJobStore.h"
#include "core/ToolRegistry.h"

namespace MeshFlow::Blender {
// Registers the Blender Processing tools (module "blender"):
//   blender.pipeline_start / pipeline_status         Phase 1 + Phase 2 of a fresh pack
//   blender.assets_list / assets_rerender / assets_relod / assets_rebake / assets_rename
//   blender.operators_list / operators_describe / operator_run
//   blender.settings_describe / settings_set
//   blender.scripts_list / script_run
//   blender.job_status
// The asset and operator tools talk to the Blender worker MeshFlow last used; with a
// `blend` argument they attach to (or launch) a worker for that finished project.
void registerTools(ToolRegistry& registry,const QString& storeDirectory=dataDirectory());

// Re-reads the bridge files for a record, updates and stores it, and writes the
// downstream event once the job is terminal. Shared by the UI monitor and the tools.
JobRecord refreshJob(JobStore& store,JobRecord record,Observation* observation=nullptr);
}
