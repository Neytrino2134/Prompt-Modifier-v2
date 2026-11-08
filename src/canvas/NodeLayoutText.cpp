#include "DataReaderLayout.h"
#include "NodeLayoutFamilies.h"
#include "TextInputLayout.h"
#include "NoteLayout.h"
#include "PromptProcessorLayout.h"
#include "core/text/TextNodeStates.h"
#include <algorithm>

namespace Canvas::Layout {

void appendTextInputFields(const Context &context) {
    auto &fields = context.fields;
    const TextInputLayout layout(context.node);

    NodeTextFieldSpec spec;
    spec.fieldKey = "content";
    spec.bounds = layout.field();
    spec.font = makeNodeFont(9.5f, QFont::Normal);
    spec.padding = QMarginsF(12.0, 10.0, 12.0, 10.0);
    spec.placeholder = "Type your notes here...";
    spec.focusedBorderColor = QColor(56, 189, 248);
    spec.borderColor = QColor(30, 41, 59);
    spec.borderRadius = 5.0f;
    fields.push_back(spec);
}

void appendNoteFields(const Context &context) {
    const auto &node = context.node;
    auto &fields = context.fields;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;
    const float contentH = context.contentHeight;
    auto noteState = Core::Text::NoteNodeState::fromNode(node);
    const NoteLayout layout(node,noteState);
    if(layout.reference) {
        for(int i=layout.offset;i<layout.count&&i<layout.offset+layout.capacity();++i) {
            NodeTextFieldSpec spec;spec.fieldKey="note_caption_"+noteState.references[i].id;
            spec.bounds=layout.caption(i);spec.font=makeNodeFont(8.5f,QFont::Normal);
            spec.placeholder="Caption";spec.padding=QMarginsF(6,5,6,5);spec.borderRadius=3;
            fields.push_back(spec);
        }
        return;
    }
    {
        NodeTextFieldSpec spec;
        spec.fieldKey = "content";
        spec.bounds = layout.field();
        spec.alignment = noteState.style.textAlign == "center" ? Qt::AlignHCenter
                         : noteState.style.textAlign == "right" ? Qt::AlignRight : Qt::AlignLeft;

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
}

void appendPromptProcessorFields(const Context &context) {
    const PromptProcessorLayout layout(context.node);
    auto &fields = context.fields;
    const auto add = [&](const char *key, const QRectF &panel, const QString &placeholder, bool readOnly = false) {
        NodeTextFieldSpec spec;
        spec.fieldKey = key;
        spec.bounds = PromptProcessorLayout::field(panel);
        spec.font = makeNodeFont(8.5f, QFont::Normal);
        spec.padding = QMarginsF(8.0, 6.0, 8.0, 6.0);
        spec.placeholder = placeholder;
        spec.readOnly = readOnly;
        spec.textColor = readOnly ? QColor(139, 170, 190) : QColor(222, 238, 255);
        spec.placeholderColor = QColor(120, 146, 169);
        spec.focusedBorderColor = QColor(0, 197, 230);
        spec.borderColor = QColor(35, 54, 71);
        spec.borderRadius = 6.0f;
        spec.backgroundColor = QColor(18, 29, 43);
        fields.push_back(spec);
    };
    using L = PromptProcessorLayout;
    if (layout.multiview) {
        add("multiview_prompt", layout.promptPanel(),
            L::text("Architect instructions for 3D turnaround...", "Инструкции архитектора для 3D-разворота..."));
        add("multiview_output", layout.resultPanel(),
            L::text("The generated 4-view turnaround prompt will appear here...",
                    "Здесь появится сгенерированный промпт для 4-ракурсного листа..."));
        return;
    }
    add("content", layout.inputPanel(), L::text("Add to or edit the prompt...", "Дополните или отредактируйте промпт..."), layout.textConnected);
    add("instructions", layout.outputPanel(), L::text("Processed prompt will appear here...", "Обработанный промпт появится здесь..."));
}

void appendTranslatorFields(const Context &context) {
    const auto &node = context.node;
    auto &fields = context.fields;
    const float contentY = context.contentY;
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
}

void appendPromptSanitizerFields(const Context &context) {
    const auto &node = context.node;
    auto &fields = context.fields;
    const float contentY = context.contentY;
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
}

void appendVideoPromptProcessorFields(const Context &context) {
    auto &fields = context.fields;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;
    const float contentH = context.contentHeight;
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
}

void appendPromptAnalyzerFields(const Context &context) {
    const auto &node = context.node;
    auto &fields = context.fields;
    const float contentY = context.contentY;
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

    const char *fieldsKeys[] = {"environment", "characters", "action", "emotion", "style"};
    const char *placeholders[] = {"Environment / setting description...",
                                  "Main characters, physical appearance...", "Actions and interactions...",
                                  "Emotion, mood and feeling...", "Art style, lighting, palette..."};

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
}

void appendImageAnalyzerFields(const Context &context) {
    const auto &node = context.node;
    auto &fields = context.fields;
    const float contentY = context.contentY;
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
}

void appendDataReaderFields(const Context &context) {
    const auto &node=context.node;
    const DataReaderLayout layout(node);
    if(!layout.showText)return;
    auto &fields=context.fields;
    NodeTextFieldSpec spec;
    spec.fieldKey = "content";
    spec.bounds = layout.text();
    const auto* input=node.findPort("in_data");
    spec.readOnly=input&&input->isConnected;
    spec.font = makeNodeFont(8.0f, QFont::Normal);
    spec.padding = QMarginsF(6.0, 6.0, 6.0, 6.0);
    spec.placeholder = "Read data will appear here...";
    spec.focusedBorderColor = QColor(13, 148, 136);
    spec.borderColor = QColor(47, 59, 82);
    spec.borderRadius = 5.0f;
    spec.backgroundColor = QColor(24, 32, 47);
    fields.push_back(spec);
}

void appendGeminiChatFields(const Context &context) {
    const auto &node = context.node;
    auto &fields = context.fields;
    const float contentW = context.contentWidth;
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
}

void appendThreeDGeneratorFields(const Context &context) {
    const auto &node = context.node;
    auto &fields = context.fields;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;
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
}

} // namespace Canvas::Layout
