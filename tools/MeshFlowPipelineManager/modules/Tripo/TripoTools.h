#pragma once

namespace MeshFlow { class ToolRegistry; }

// AI 3D Generation stage: MeshFlow drives Tripo Studio through the FAB Publisher Assistant
// (MeshFlow -> bridge -> side panel -> Studio tab). The pack's Tripo preset stays with the pack;
// exported models move into their asset folders. Generation spends paid credits: those tools
// need the user's approval every time.
namespace MeshFlow::Tripo {
void registerTools(ToolRegistry& registry);
}
