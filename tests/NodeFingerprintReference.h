#pragma once
#include "rendering/NodeRenderFingerprint.h"
#include "rendering/NodeAppearance.h"
#include "canvas/CanvasTextController.h"
namespace BenchmarkReference {
size_t legacyContentHash(const Canvas::NodeEntity &node, const Canvas::CanvasTextController *textController) {
    std::string s = std::to_string(Canvas::NodeVisualGeometry::buttonSize) + ":" +
                    std::to_string(Canvas::NodeVisualGeometry::controlRadius) + ":" +
                    std::to_string(Canvas::NodeVisualGeometry::frameRadius) + ":" +
                    std::string(Rendering::NodeAppearance::filledIcons ? "FILLED:" : "OUTLINE:") +
                    std::to_string(node.getVersion()) + ":" + (node.isCollapsed() ? "C1" : "C0") + ":" +
                    (node.isPinned() ? "P1" : "P0") + ":" + (node.isResizeGripHovered() ? "GH1" : "GH0") +
                    ":" + (node.isTextEditing() ? "E1" : "E0") + ":" +
                    (node.isAutoDownload() ? "AD1" : "AD0") + ":" + (node.isBatchApiMode() ? "BM1" : "BM0") +
                    ":" + (node.isGenerating() ? "G1" : "G0") + ":" + "HB" +
                    std::to_string(node.getHoveredHeaderButton()) + ":" + node.getTitle() + ":" +
                    node.getSubtitle() + ":" + node.getContentText() + ":" + node.getImagePathA() + ":" +
                    node.getImagePathB() + ":" + node.getOutputImagePath() + ":" + node.getAspectRatio() +
                    ":" + node.getResolution() + ":" + node.getModel();
    if (textController && textController->getActiveNodeId() == node.getId()) {
        const auto *session = textController->getSession();
        if (session) {
            s += ":TXT:" + session->fieldKey + ":" + std::to_string(session->cursorPosition) + ":" +
                 std::to_string(session->anchorPosition) + ":" + (session->caretVisible ? "V1" : "V0") + ":" +
                 std::to_string(session->scrollY);
        }
    }
    for (const auto &[k, v] : node.getProperties()) {
        if (k.rfind("react_", 0) != 0)
            s += ";" + k + "=" + v;
    }
    for (const auto &p : node.getInputPorts()) {
        s += ";" + p.id + ":" + p.name + ":" + (p.isConnected ? "1" : "0");
    }
    for (const auto &p : node.getOutputPorts()) {
        s += ";" + p.id + ":" + p.name + ":" + (p.isConnected ? "1" : "0");
    }
    return std::hash<std::string>{}(s);
}
} // namespace BenchmarkReference
