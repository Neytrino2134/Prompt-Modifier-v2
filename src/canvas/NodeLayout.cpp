#include "NodeLayout.h"
#include <QFont>
#include <algorithm>

namespace Canvas {

static QFont makeNodeFont(float pointSize, QFont::Weight weight = QFont::Normal) {
    QFont font("PT Root UI");
    font.setPointSizeF(pointSize);
    font.setWeight(weight);
    font.setStyleStrategy(QFont::PreferAntialias);
    return font;
}

std::vector<NodeTextFieldSpec> NodeLayout::getTextFields(const NodeEntity& node) {
    std::vector<NodeTextFieldSpec> fields;
    if (node.isCollapsed()) return fields;

    float hdrH = node.getHeaderHeight();
    float contentY = hdrH + 6.0f;
    float contentW = node.getBounds().width - 20.0f;
    float contentH = node.getBounds().height - hdrH - 16.0f;

    switch (node.getKind()) {
        case NodeKind::TextInput: {
            float libH = 26.0f;
            float textY = contentY + libH + 6.0f;
            float textH = contentH - libH - 8.0f;

            NodeTextFieldSpec spec;
            spec.fieldKey = "content";
            spec.bounds = QRectF(10.0f, textY, contentW, textH);
            spec.font = makeNodeFont(9.5f, QFont::Normal);
            spec.padding = QMarginsF(8.0, 8.0, 8.0, 8.0);
            spec.placeholder = "Type your notes here...";
            spec.focusedBorderColor = QColor(56, 189, 248);
            spec.borderColor = QColor(30, 41, 59);
            spec.borderRadius = 5.0f;
            fields.push_back(spec);
            break;
        }

        case NodeKind::ImageEditor: {
            float leftW = (contentW - 12.0f) * 0.46f;
            float leftX = 10.0f;
            float modeTabsH = 26.0f;
            float modelSelectY = contentY + modeTabsH + 6.0f;
            float modelSelectH = 26.0f;
            float arSelectY = modelSelectY + modelSelectH + 6.0f;
            float arSelectH = 26.0f;
            float seqBoxY = arSelectY + arSelectH + 6.0f;
            float seqBoxH = 68.0f;
            float promptHdrY = seqBoxY + seqBoxH + 8.0f;
            float promptHdrH = 24.0f;
            float promptInputY = promptHdrY + promptHdrH + 4.0f;
            float promptInputH = std::max(50.0f, (contentY + contentH) - promptInputY);

            NodeTextFieldSpec spec;
            spec.fieldKey = "content";
            spec.bounds = QRectF(leftX, promptInputY, leftW, promptInputH);
            spec.font = makeNodeFont(8.0f, QFont::Normal);
            spec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
            spec.placeholder = "Add to or edit the prompt...";
            spec.focusedBorderColor = QColor(139, 92, 246);
            spec.borderColor = QColor(51, 65, 85);
            spec.borderRadius = 5.0f;
            fields.push_back(spec);
            break;
        }

        case NodeKind::ImageOutput: {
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
            break;
        }

        case NodeKind::Note: {
            NodeTextFieldSpec spec;
            spec.fieldKey = "content";
            spec.bounds = QRectF(10.0f, contentY, contentW, contentH);
            spec.font = makeNodeFont(9.0f, QFont::Normal);
            spec.padding = QMarginsF(8.0, 8.0, 8.0, 8.0);
            spec.placeholder = "Write a note...";
            spec.focusedBorderColor = QColor(251, 191, 36);
            spec.borderColor = QColor(47, 59, 82);
            spec.borderRadius = 5.0f;
            fields.push_back(spec);
            break;
        }

        case NodeKind::PromptProcessor:
        case NodeKind::VideoPromptProcessor: {
            float halfH = (contentH - 8.0f) * 0.5f;

            NodeTextFieldSpec promptSpec;
            promptSpec.fieldKey = "content";
            promptSpec.bounds = QRectF(10.0f, contentY, contentW, halfH);
            promptSpec.font = makeNodeFont(8.5f, QFont::Normal);
            promptSpec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
            promptSpec.placeholder = "Prompt template...";
            promptSpec.focusedBorderColor = QColor(56, 189, 248);
            promptSpec.borderColor = QColor(47, 59, 82);
            promptSpec.borderRadius = 5.0f;
            fields.push_back(promptSpec);

            NodeTextFieldSpec instrSpec;
            instrSpec.fieldKey = "instructions";
            instrSpec.bounds = QRectF(10.0f, contentY + halfH + 8.0f, contentW, halfH);
            instrSpec.font = makeNodeFont(8.5f, QFont::Normal);
            instrSpec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
            instrSpec.placeholder = "Instructions / modification rules...";
            instrSpec.focusedBorderColor = QColor(139, 92, 246);
            instrSpec.borderColor = QColor(47, 59, 82);
            instrSpec.borderRadius = 5.0f;
            fields.push_back(instrSpec);
            break;
        }

        case NodeKind::ImageInput:
        case NodeKind::ImageViewer:
        case NodeKind::MediaViewer:
        case NodeKind::RerouteDot:
            // These nodes do not have primary text input areas in the body
            break;

        default: {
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
            break;
        }
    }

    return fields;
}

std::optional<NodeTextFieldSpec> NodeLayout::hitTestTextField(const NodeEntity& node, const QPointF& nodeLocalPos) {
    auto fields = getTextFields(node);
    for (const auto& f : fields) {
        if (f.bounds.contains(nodeLocalPos)) {
            return f;
        }
    }
    return std::nullopt;
}

std::optional<NodeTextFieldSpec> NodeLayout::findTextField(const NodeEntity& node, const std::string& fieldKey) {
    auto fields = getTextFields(node);
    for (const auto& f : fields) {
        if (f.fieldKey == fieldKey) {
            return f;
        }
    }
    return std::nullopt;
}

} // namespace Canvas
