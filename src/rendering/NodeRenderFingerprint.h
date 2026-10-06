#pragma once
#include "NodeUiRenderer.h"
namespace Rendering {
size_t computeContentHash(const Canvas::NodeEntity& node, const Canvas::CanvasTextController* textController);
}
