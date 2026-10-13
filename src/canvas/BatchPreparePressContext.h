#pragma once
#include "NodeEntity.h"
#include "core/batch/BatchPrepareNodeState.h"

namespace UI {
// One state snapshot and one geometry calculation for a Batch Prepare click.
struct BatchPreparePressContext {
    Core::Batch::BatchPrepareNodeState state;
    float nw, nh, contentY, topBarH = 26.0f, contentW;
    float colGap = 8.0f, colY, colH, colW;
    explicit BatchPreparePressContext(const Canvas::NodeEntity &node)
        : state(Core::Batch::BatchPrepareNodeState::fromNode(node)), nw(node.getBounds().width),
          nh(node.getBounds().height), contentY(node.getHeaderHeight() + 6.0f), contentW(nw - 20.0f),
          colY(contentY + topBarH + 8.0f), colH(nh - colY - 12.0f), colW((contentW - 3.0f * colGap) / 4.0f) {}
};
} // namespace UI
