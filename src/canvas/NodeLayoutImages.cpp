#include "ImageOutputLayout.h"
#include "ImageEditorLayout.h"
#include "NodeLayoutFamilies.h"
#include "core/text/TextNodeStates.h"
#include <algorithm>

namespace Canvas::Layout {

void appendImageEditorFields(const Context &context) {
    const auto &node = context.node;
    auto &fields = context.fields;
    const ImageEditorLayout layout(node);

    NodeTextFieldSpec spec;
    spec.fieldKey = "content";
    spec.bounds = layout.prompt();
    spec.font = makeNodeFont(8.0f, QFont::Normal);
    spec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
    spec.placeholder = "Add to or edit the prompt...";
    for (const auto &port : node.getInputPorts())
        if (port.id == "in_prompt")
            spec.readOnly = port.isConnected;
    spec.focusedBorderColor = QColor(0, 188, 235);
    spec.borderColor = QColor(51, 65, 85);
    spec.borderRadius = 5.0f;
    fields.push_back(spec);
}

void appendImageOutputFields(const Context &context) {
    auto &fields = context.fields;
    const float contentW = context.contentWidth;
    const ImageOutputLayout layout(context.node);
    const float promptBoxY=layout.promptBoxY, promptBoxH=layout.promptBoxH;

    NodeTextFieldSpec spec;
    spec.fieldKey = "content";
    spec.bounds = QRectF(10.0f, promptBoxY, contentW, promptBoxH);
    spec.font = makeNodeFont(8.5f, QFont::Normal);
    spec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
    spec.placeholder = "Enter prompt here...";
    spec.focusedBorderColor = QColor(56, 189, 248);
    spec.borderColor = QColor(51, 65, 85);
    spec.borderRadius = 6.0f;
    fields.push_back(spec);
}

} // namespace Canvas::Layout
