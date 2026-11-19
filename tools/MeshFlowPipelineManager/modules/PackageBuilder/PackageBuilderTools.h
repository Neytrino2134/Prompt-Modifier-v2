#pragma once
#include "core/ToolRegistry.h"

namespace MeshFlow::Package {
// Registers the working Package Builder operations:
//   package.scan_project       find category folders, count files and sizes (read-only)
//   package.build_archives     build, validate and publish one ZIP per package
//   package.validate_archives  re-check existing archives (read-only)
// The Package Builder page calls exactly these tools through the ToolDispatcher.
void registerTools(ToolRegistry& registry);
}
