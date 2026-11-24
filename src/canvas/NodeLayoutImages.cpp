#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "ImageEditorLayout.h"
#include "IconConverterLayout.h"
#include "NodeLayoutFamilies.h"
#include "core/text/TextNodeStates.h"
#include <algorithm>

namespace Canvas::Layout {

void appendImageInputFields(const Context &context) {
    NodeTextFieldSpec spec;
    spec.fieldKey = "asset_name";
    spec.bounds = ImageInputLayout(context.node).assetNameInputBox();
    spec.font = makeNodeFont(8.0f, QFont::DemiBold);
    spec.multiline = false;
    spec.placeholder = "Asset name";
    context.fields.push_back(spec);
}

// Icon Converter: the editable icon name (the .ico file is saved under it).
void appendIconConverterFields(const Context &context) {
    NodeTextFieldSpec spec;
    spec.fieldKey = "icon_name";
    spec.bounds = IconConverterLayout(context.node).nameField;
    spec.font = makeNodeFont(8.5f, QFont::DemiBold);
    spec.multiline = false;
    spec.placeholder = "Icon name";
    context.fields.push_back(spec);
}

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
        if (port.id == "in_prompt") {
            spec.readOnly = port.isConnected;
            if (port.isConnected)
                spec.placeholder = "Connected from upstream prompt...";
        }
    spec.focusedBorderColor = QColor(0, 188, 235);
    spec.borderColor = QColor(51, 65, 85);
    spec.borderRadius = 5.0f;
    fields.push_back(spec);
}

void appendImageOutputFields(const Context &context) {
    auto &fields = context.fields;
    const ImageOutputLayout layout(context.node);

    NodeTextFieldSpec spec;
    spec.fieldKey = "content";
    spec.bounds = layout.promptRect();
    spec.font = makeNodeFont(8.5f, QFont::Normal);
    spec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
    spec.placeholder = "Enter prompt here...";
    spec.readOnly=context.node.getProperty("output_live_prompt","0")=="1";
    spec.focusedBorderColor = QColor(56, 189, 248);
    spec.borderColor = QColor(51, 65, 85);
    spec.borderRadius = 6.0f;
    fields.push_back(spec);
}

} // namespace Canvas::Layout
