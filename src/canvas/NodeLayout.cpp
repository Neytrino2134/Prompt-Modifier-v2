#include "NodeLayout.h"
#include "../core/text/TextNodeStates.h"
#include <QFont>
#include <QGuiApplication>
#include <algorithm>

namespace Canvas {

static QFont makeNodeFont(float pointSize, QFont::Weight weight = QFont::Normal) {
    QFont font=QGuiApplication::font();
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
            auto noteState = Core::Text::NoteNodeState::fromNode(node);
            if (noteState.activeTab != "reference") {
                float tabH = 26.0f;
                float libH = 24.0f;
                float fmtH = 24.0f;
                float textY = contentY + tabH + 4.0f + libH + 4.0f + fmtH + 6.0f;
                float textH = std::max(40.0f, contentH - (tabH + 4.0f + libH + 4.0f + fmtH + 8.0f));

                NodeTextFieldSpec spec;
                spec.fieldKey = "content";
                spec.bounds = QRectF(10.0f, textY, contentW, textH);

                float ptSize = std::clamp(static_cast<float>(noteState.style.fontSize) * 0.75f, 7.5f, 36.0f);
                QFont::Weight weight = noteState.style.isBold ? QFont::Bold : QFont::Normal;
                QFont f = makeNodeFont(ptSize, weight);
                f.setItalic(noteState.style.isItalic);
                spec.font = f;

                if (!noteState.style.color.empty()) {
                    spec.textColor = QColor(QString::fromStdString(noteState.style.color));
                } else {
                    spec.textColor = QColor(248, 250, 252);
                }

                spec.padding = QMarginsF(8.0, 8.0, 8.0, 8.0);
                spec.placeholder = "Write a note...";
                spec.focusedBorderColor = QColor(8, 145, 178);
                spec.borderColor = QColor(30, 41, 59);
                spec.borderRadius = 5.0f;
                fields.push_back(spec);
            }
            break;
        }

        case NodeKind::PromptProcessor: {
            float totalW = node.getBounds().width;
            float totalH = node.getBounds().height;
            float padX = 12.0f;
            float boxW = totalW - 24.0f;

            float inputY = contentY + 20.0f;
            float boxH = std::max(50.0f, (totalH - contentY - 20.0f - 20.0f - 30.0f - 42.0f - 16.0f) * 0.5f);

            NodeTextFieldSpec promptSpec;
            promptSpec.fieldKey = "content";
            promptSpec.bounds = QRectF(padX, inputY, boxW, boxH);
            promptSpec.font = makeNodeFont(8.5f, QFont::Normal);
            promptSpec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
            promptSpec.placeholder = "Enter input prompt or connect node...";
            promptSpec.focusedBorderColor = QColor(99, 102, 241);
            promptSpec.borderColor = QColor(47, 59, 82);
            promptSpec.borderRadius = 6.0f;
            promptSpec.backgroundColor = QColor(24, 32, 47);
            fields.push_back(promptSpec);

            float outY = promptSpec.bounds.bottom() + 24.0f;
            NodeTextFieldSpec instrSpec;
            instrSpec.fieldKey = "instructions";
            instrSpec.bounds = QRectF(padX, outY, boxW, boxH);
            instrSpec.font = makeNodeFont(8.5f, QFont::Normal);
            instrSpec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
            instrSpec.placeholder = "Enhanced result will appear here...";
            instrSpec.focusedBorderColor = QColor(139, 92, 246);
            instrSpec.borderColor = QColor(47, 59, 82);
            instrSpec.borderRadius = 6.0f;
            instrSpec.backgroundColor = QColor(24, 32, 47);
            fields.push_back(instrSpec);
            break;
        }

        case NodeKind::Translator: {
            float totalW = node.getBounds().width;
            float totalH = node.getBounds().height;
            float padX = 12.0f;
            float boxW = totalW - 24.0f;

            float topBarH = 36.0f;
            float labelH = 18.0f;
            float boxH = std::max(50.0f, (totalH - contentY - topBarH - (labelH * 2.0f) - 20.0f) * 0.5f);

            NodeTextFieldSpec inputSpec;
            inputSpec.fieldKey = "content";
            inputSpec.bounds = QRectF(padX, contentY + topBarH + labelH + 4.0f, boxW, boxH);
            inputSpec.font = makeNodeFont(8.5f, QFont::Normal);
            inputSpec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
            inputSpec.placeholder = "Enter text to translate...";
            inputSpec.focusedBorderColor = QColor(37, 99, 235);
            inputSpec.borderColor = QColor(47, 59, 82);
            inputSpec.borderRadius = 6.0f;
            inputSpec.backgroundColor = QColor(24, 32, 47);
            fields.push_back(inputSpec);

            float outY = inputSpec.bounds.bottom() + labelH + 8.0f;
            NodeTextFieldSpec outSpec;
            outSpec.fieldKey = "translated_text";
            outSpec.bounds = QRectF(padX, outY, boxW, boxH);
            outSpec.font = makeNodeFont(8.5f, QFont::Normal);
            outSpec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
            outSpec.placeholder = "Translated prompt will appear here...";
            outSpec.focusedBorderColor = QColor(59, 130, 246);
            outSpec.borderColor = QColor(47, 59, 82);
            outSpec.borderRadius = 6.0f;
            outSpec.backgroundColor = QColor(24, 32, 47);
            fields.push_back(outSpec);
            break;
        }

        case NodeKind::PromptSanitizer: {
            float totalW = node.getBounds().width;
            float totalH = node.getBounds().height;
            float padX = 12.0f;
            float boxW = totalW - 24.0f;
            float btnH = 34.0f;
            float boxH = totalH - contentY - btnH - 24.0f;

            NodeTextFieldSpec spec;
            spec.fieldKey = "content";
            spec.bounds = QRectF(padX, contentY + 4.0f, boxW, boxH);
            spec.font = makeNodeFont(8.5f, QFont::Normal);
            spec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
            spec.placeholder = "Sanitized prompt will appear here...";
            spec.focusedBorderColor = QColor(8, 145, 178);
            spec.borderColor = QColor(47, 59, 82);
            spec.borderRadius = 6.0f;
            spec.backgroundColor = QColor(24, 32, 47);
            fields.push_back(spec);
            break;
        }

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

        case NodeKind::PromptAnalyzer: {
            float totalW = node.getBounds().width;
            float totalH = node.getBounds().height;
            float padX = 12.0f;
            float boxW = totalW - 24.0f;

            float btnH = 32.0f;
            float btnY = totalH - 42.0f;
            float chkY = btnY - 24.0f;
            float availableH = chkY - contentY - 8.0f;
            float subpanelH = availableH / 5.0f;
            float labelH = 16.0f;
            float boxH = std::max(26.0f, subpanelH - labelH - 4.0f);

            const char* fieldsKeys[] = {"environment", "characters", "action", "emotion", "style"};
            const char* placeholders[] = {
                "Environment / setting description...",
                "Main characters, physical appearance...",
                "Actions and interactions...",
                "Emotion, mood and feeling...",
                "Art style, lighting, palette..."
            };

            for (int i = 0; i < 5; ++i) {
                float curY = contentY + i * subpanelH + labelH + 2.0f;
                NodeTextFieldSpec spec;
                spec.fieldKey = fieldsKeys[i];
                spec.bounds = QRectF(padX, curY, boxW, boxH);
                spec.font = makeNodeFont(8.0f, QFont::Normal);
                spec.padding = QMarginsF(6.0, 4.0, 6.0, 4.0);
                spec.placeholder = placeholders[i];
                spec.focusedBorderColor = QColor(139, 92, 246);
                spec.borderColor = QColor(47, 59, 82);
                spec.borderRadius = 5.0f;
                spec.backgroundColor = QColor(24, 32, 47);
                fields.push_back(spec);
            }
            break;
        }

        case NodeKind::ImageAnalyzer: {
            float totalW = node.getBounds().width;
            float totalH = node.getBounds().height;
            float padX = 12.0f;
            float boxW = totalW - 24.0f;

            float chainBtnH = 30.0f;
            float chainBtnY = totalH - 40.0f;
            float chkY = chainBtnY - 22.0f;

            float imgH = 130.0f;
            float actionBtnH = 26.0f;
            float descLabelY = contentY + imgH + actionBtnH + 14.0f;
            float descFieldY = descLabelY + 18.0f;
            float descFieldH = std::max(50.0f, chkY - descFieldY - 6.0f);

            NodeTextFieldSpec spec;
            spec.fieldKey = "content";
            spec.bounds = QRectF(padX, descFieldY, boxW, descFieldH);
            spec.font = makeNodeFont(8.5f, QFont::Normal);
            spec.padding = QMarginsF(6.0, 6.0, 6.0, 6.0);
            spec.placeholder = "Prompt description will appear here...";
            spec.focusedBorderColor = QColor(217, 119, 6);
            spec.borderColor = QColor(47, 59, 82);
            spec.borderRadius = 5.0f;
            spec.backgroundColor = QColor(24, 32, 47);
            fields.push_back(spec);
            break;
        }

        case NodeKind::DataReader: {
            float totalW = node.getBounds().width;
            float totalH = node.getBounds().height;
            float padX = 12.0f;
            float boxW = totalW - 24.0f;

            float readBtnH = 32.0f;
            float readBtnY = totalH - 42.0f;
            float mediaAreaH = 170.0f;
            float textY = contentY + mediaAreaH + 6.0f;
            float textH = std::max(40.0f, readBtnY - textY - 8.0f);

            NodeTextFieldSpec spec;
            spec.fieldKey = "content";
            spec.bounds = QRectF(padX, textY, boxW, textH);
            spec.font = makeNodeFont(8.0f, QFont::Normal);
            spec.padding = QMarginsF(6.0, 6.0, 6.0, 6.0);
            spec.placeholder = "Read data will appear here...";
            spec.focusedBorderColor = QColor(13, 148, 136);
            spec.borderColor = QColor(47, 59, 82);
            spec.borderRadius = 5.0f;
            spec.backgroundColor = QColor(24, 32, 47);
            fields.push_back(spec);
            break;
        }

        case NodeKind::PromptSequenceEditor: {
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
            break;
        }

        case NodeKind::ImageSequenceGenerator: {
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
            break;
        }

        case NodeKind::GeminiChat: {
            float composerH = 92.0f;
            float composerY = node.getBounds().height - composerH - 12.0f;
            float composerW = contentW;

            NodeTextFieldSpec spec;
            spec.fieldKey = "chat_input";
            spec.bounds = QRectF(12.0f, composerY + 4.0f, composerW - 40.0f, composerH - 8.0f);
            spec.font = makeNodeFont(8.5f, QFont::Normal);
            spec.padding = QMarginsF(6.0, 6.0, 6.0, 6.0);
            spec.placeholder = "Ask Gemini... (Enter to send, Shift+Enter for new line)";
            spec.focusedBorderColor = QColor(16, 185, 129);
            spec.borderColor = QColor(47, 59, 82);
            spec.borderRadius = 6.0f;
            spec.backgroundColor = QColor(24, 32, 47);
            fields.push_back(spec);
            break;
        }

        case NodeKind::ImageInput:
        case NodeKind::ImageViewer:
        case NodeKind::MediaViewer:
        case NodeKind::ComfyWorkflow:
        case NodeKind::RerouteDot:
        case NodeKind::ThreeDViewer:
            // These nodes do not have primary text input areas in the body
            break;

        case NodeKind::ThreeDGenerator: {
            if (node.getProperty("threed_tab", "preview3d") == "preview3d") {
                float promptY = contentY + 224.0f;
                float promptH = 44.0f;
                NodeTextFieldSpec spec;
                spec.fieldKey = "threed_prompt";
                spec.bounds = QRectF(10.0f, promptY, contentW, promptH);
                spec.font = makeNodeFont(8.0f, QFont::Normal);
                spec.padding = QMarginsF(6.0, 6.0, 6.0, 6.0);
                spec.placeholder = "Prompt / instructions for 3D generation...";
                spec.focusedBorderColor = QColor(0, 210, 255);
                spec.borderColor = QColor(47, 59, 82);
                spec.borderRadius = 4.0f;
                fields.push_back(spec);
            }
            break;
        }

        case NodeKind::BatchPrepare:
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
