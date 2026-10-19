#include "debug/IdleCpuProfiler.h"
#include "NodeRenderFingerprint.h"
#include "NodeAppearance.h"
#include "canvas/CanvasTextController.h"
#include <functional>
#include <string_view>
#include <type_traits>
#include <QDateTime>

namespace Rendering {
namespace {
class Fingerprint {
  public:
    void append(std::string_view value) { combine(std::hash<std::string_view>{}(value)); }
    template <class T>
        requires std::is_arithmetic_v<T>
    void append(T value) {
        combine(std::hash<T>{}(value));
    }
    size_t value() const { return m_value; }

  private:
    void combine(size_t value) {
        m_value ^= value + size_t(0x9e3779b97f4a7c15ULL) + (m_value << 6) + (m_value >> 2);
    }
    size_t m_value{0};
};
} // namespace

size_t computeContentHash(const Canvas::NodeEntity &node,
                          const Canvas::CanvasTextController *textController) {
    PM_CPU_SCOPE("computeContentHash");
    // Hash components directly. Do not copy node text/properties into a growing
    // temporary string on every presented frame. Selection/hover remain GPU overlays.
    Fingerprint hash;
    hash.append(Canvas::NodeVisualGeometry::buttonSize);
    hash.append(Canvas::NodeVisualGeometry::controlRadius);
    hash.append(Canvas::NodeVisualGeometry::frameRadius);
    hash.append(NodeAppearance::filledIcons);
    hash.append(node.getVersion());
    hash.append(node.isCollapsed());
    hash.append(node.isPinned());
    hash.append(node.isResizeGripHovered());
    hash.append(node.isTextEditing());
    hash.append(node.isAutoDownload());
    hash.append(node.isBatchApiMode());
    hash.append(node.isGenerating());
    if(node.getKind()==Canvas::NodeKind::ImageEditor&&node.isGenerating())hash.append(QDateTime::currentMSecsSinceEpoch()/50);
    hash.append(node.getHoveredHeaderButton());
    for (const auto *value : {&node.getTitle(), &node.getSubtitle(), &node.getContentText(),
                              &node.getImagePathA(), &node.getImagePathB(), &node.getOutputImagePath(),
                              &node.getAspectRatio(), &node.getResolution(), &node.getModel()})
        hash.append(*value);

    if (textController && textController->getActiveNodeId() == node.getId()) {
        if (const auto *session = textController->getSession()) {
            hash.append("text-session");
            hash.append(session->fieldKey);
            hash.append(session->cursorPosition);
            hash.append(session->anchorPosition);
            hash.append(session->caretVisible);
            hash.append(session->scrollY);
        }
    }
    hash.append("properties");
    for (const auto &[key, value] : node.getProperties()) {
        if (key.rfind("react_", 0) == 0)
            continue;
        hash.append(key);
        hash.append(value);
    }
    for (const auto *ports : {&node.getInputPorts(), &node.getOutputPorts()}) {
        hash.append(ports->size());
        for (const auto &port : *ports) {
            hash.append(port.id);
            hash.append(port.name);
            hash.append(port.isConnected);
        }
    }
    return hash.value();
}
} // namespace Rendering
