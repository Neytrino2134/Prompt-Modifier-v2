#pragma once
#include <QString>
#include <functional>

namespace Commands { class CommandHistory; }

namespace Canvas {
class CanvasScene;

enum class NodeAlignMode {
    Left,
    CenterHorizontal,
    Right,
    Top,
    CenterVertical,
    Bottom,
    DistributeHorizontally,
    DistributeVertically,
    PackHorizontally, // flush, left to right
    PackVertically,   // flush, top to bottom
    Optimize          // everything slides up and left until it touches its neighbours
};

// Scene edits use the caller's history. UI notification remains owned by the widget.
void alignSelectedEntities(CanvasScene& scene, Commands::CommandHistory& history,
                           NodeAlignMode mode, const std::function<void(const QString&)>& status);
} // namespace Canvas
