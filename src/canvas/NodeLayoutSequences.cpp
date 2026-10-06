#include "NodeLayoutFamilies.h"
#include "core/text/TextNodeStates.h"
#include <algorithm>

namespace Canvas::Layout {

void appendPromptSequenceEditorFields(const Context& context) {
    const auto& node = context.node;
    auto& fields = context.fields;
    const float contentY = context.contentY;
    float totalW = node.getBounds().width;
                float totalH = node.getBounds().height;
                float padX = 12.0f;
                float boxW = totalW - 24.0f;

                // Instructions at top
                float instrY = contentY + 34.0f;
                float instrH = 46.0f;
                NodeTextFieldSpec instrSpec;
                instrSpec.fieldKey = "instructions";
                instrSpec.bounds = QRectF(padX, instrY, boxW, instrH);
                instrSpec.font = makeNodeFont(8.0f, QFont::Normal);
                instrSpec.padding = QMarginsF(6.0, 4.0, 6.0, 4.0);
                instrSpec.placeholder = "Instructions / modification rules...";
                instrSpec.focusedBorderColor = QColor(168, 85, 247);
                instrSpec.borderColor = QColor(47, 59, 82);
                instrSpec.borderRadius = 5.0f;
                instrSpec.backgroundColor = QColor(24, 32, 47);
                fields.push_back(instrSpec);

                // Selected prompt at bottom
                float btnH = 34.0f;
                float btnY = totalH - 42.0f;
                float promptH = 54.0f;
                float promptY = btnY - promptH - 6.0f;
                NodeTextFieldSpec promptSpec;
                promptSpec.fieldKey = "content";
                promptSpec.bounds = QRectF(padX, promptY, boxW, promptH);
                promptSpec.font = makeNodeFont(8.5f, QFont::Normal);
                promptSpec.padding = QMarginsF(6.0, 4.0, 6.0, 4.0);
                promptSpec.placeholder = "Selected scene prompt text...";
                promptSpec.focusedBorderColor = QColor(168, 85, 247);
                promptSpec.borderColor = QColor(47, 59, 82);
                promptSpec.borderRadius = 5.0f;
                promptSpec.backgroundColor = QColor(24, 32, 47);
                fields.push_back(promptSpec);
}

void appendImageSequenceGeneratorFields(const Context& context) {
    const auto& node = context.node;
    auto& fields = context.fields;
    float totalW = node.getBounds().width;
                float totalH = node.getBounds().height;
                float padX = 12.0f;
                float boxW = totalW - 24.0f;

                float bottomBarH = 36.0f;
                float bottomY = totalH - bottomBarH - 6.0f;
                float promptH = 52.0f;
                float promptY = bottomY - promptH - 6.0f;

                NodeTextFieldSpec spec;
                spec.fieldKey = "content";
                spec.bounds = QRectF(padX, promptY, boxW, promptH);
                spec.font = makeNodeFont(8.5f, QFont::Normal);
                spec.padding = QMarginsF(6.0, 4.0, 6.0, 4.0);
                spec.placeholder = "Prompt for selected frame...";
                spec.focusedBorderColor = QColor(225, 29, 72);
                spec.borderColor = QColor(47, 59, 82);
                spec.borderRadius = 5.0f;
                spec.backgroundColor = QColor(24, 32, 47);
                fields.push_back(spec);
}

} // namespace Canvas::Layout
