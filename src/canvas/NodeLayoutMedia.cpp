#include "NodeLayoutFamilies.h"
#include "core/text/TextNodeStates.h"
#include <algorithm>

namespace Canvas::Layout {

void appendThreeDViewerFields(const Context& context) {
    // These nodes do not have primary text input areas in the body
}

void appendBatchPrepareFields(const Context& context) {

}

void appendFallbackFields(const Context& context) {
    const auto& node = context.node;
    auto& fields = context.fields;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;
    const float contentH = context.contentHeight;
    NodeTextFieldSpec spec;
                spec.fieldKey = "content";
                spec.bounds = QRectF(10.0f, contentY, contentW, contentH);
                spec.font = makeNodeFont(8.5f, QFont::Normal);
                spec.padding = QMarginsF(8.0, 8.0, 8.0, 8.0);
                spec.placeholder = QString::fromStdString(node.getSubtitle().empty() ? "Enter text..." : node.getSubtitle());
                spec.focusedBorderColor = QColor(56, 189, 248);
                spec.borderColor = QColor(47, 59, 82);
                spec.borderRadius = 5.0f;
                fields.push_back(spec);
}

} // namespace Canvas::Layout
