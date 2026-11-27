#pragma once
#include "core/ToolRegistry.h"

namespace MeshFlow::Queue {
class TaskQueue;
// Agent control of the running window's Task Queue (module "task_queue"):
//   queue.status   items, steps and whether it runs
//   queue.add      packs and stages, optional Blender start options
//   queue.start    run the pending steps; UEFN and Fab draft steps need accept_effects
//   queue.pause / queue.stop / queue.retry / queue.remove
// The queue lives in the GUI thread; the handlers run their work there.
void registerTools(ToolRegistry& registry,TaskQueue* queue);
}
