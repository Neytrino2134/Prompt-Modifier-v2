#include "NodeLayoutFamilies.h"
#include "core/text/TextNodeStates.h"
#include <algorithm>

namespace Canvas::Layout {

void appendImageEditorFields(const Context& context) {
    const auto& node = context.node;
    auto& fields = context.fields;
    const float contentY = context.contentY;
    const float contentH = context.contentHeight;
    const float leftW=380.0f,leftX=10.0f;
                const float inGridY=contentY+26.0f+6.0f;
                const float inGridH=3*58.0f+2*4.0f;
                const float batchBoxY=inGridY+inGridH+8.0f;
                const float seqBoxY=batchBoxY+40.0f+8.0f;
                const float seqBoxH=node.isSequenceMode()?112.0f:52.0f;
                const float promptInputY=seqBoxY+seqBoxH+8.0f+24.0f+4.0f;
                const float promptInputH=std::max(50.0f,contentY+contentH-promptInputY);

                NodeTextFieldSpec spec;
                spec.fieldKey = "content";
                spec.bounds = QRectF(leftX, promptInputY, leftW, promptInputH);
                spec.font = makeNodeFont(8.0f, QFont::Normal);
                spec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
                spec.placeholder = "Add to or edit the prompt...";
                for(const auto& port:node.getInputPorts())if(port.id=="in_prompt")spec.readOnly=port.isConnected;
                spec.focusedBorderColor = QColor(139, 92, 246);
                spec.borderColor = QColor(51, 65, 85);
                spec.borderRadius = 5.0f;
                fields.push_back(spec);
}

void appendImageOutputFields(const Context& context) {
    auto& fields = context.fields;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;
    const float contentH = context.contentHeight;
    float actionRowH = 34.0f;
                float batchBoxH = 42.0f;
                float autoDownloadH = 18.0f;
                float aspectBoxH = 30.0f;
                float aspectLabelH = 14.0f;
                float modelBoxH = 30.0f;
                float modelLabelH = 14.0f;
                float promptBoxH = 44.0f;

                float actionRowY = contentY + contentH - actionRowH;
                float batchBoxY = actionRowY - batchBoxH - 8.0f;
                float autoDownloadY = batchBoxY - autoDownloadH - 6.0f;
                float aspectBoxY = autoDownloadY - aspectBoxH - 6.0f;
                float aspectLabelY = aspectBoxY - aspectLabelH - 2.0f;
                float modelBoxY = aspectLabelY - modelBoxH - 6.0f;
                float modelLabelY = modelBoxY - modelLabelH - 2.0f;
                float promptBoxY = modelLabelY - promptBoxH - 8.0f;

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
