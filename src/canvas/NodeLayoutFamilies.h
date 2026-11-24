#pragma once
#include "NodeLayout.h"
#include "app/BundledFontStyles.h"
#include <QGuiApplication>

namespace Canvas::Layout {
struct Context {
    const NodeEntity &node;
    std::vector<NodeTextFieldSpec> &fields;
    float headerHeight, contentY, contentWidth, contentHeight;
    Context(const NodeEntity &node, std::vector<NodeTextFieldSpec> &fields)
        : node(node), fields(fields), headerHeight(node.getHeaderHeight()), contentY(headerHeight + 6.0f),
          contentWidth(node.getBounds().width - 20.0f),
          contentHeight(node.getBounds().height - headerHeight - 16.0f) {}
};
inline QFont makeNodeFont(float pointSize, QFont::Weight weight = QFont::Normal) {
    QFont font = QGuiApplication::font();
    font.setPointSizeF(pointSize);
    App::BundledFonts::weight(font,weight);
    font.setStyleStrategy(QFont::PreferAntialias);
    return font;
}
void appendTextInputFields(const Context &context);
void appendImageInputFields(const Context &context);
void appendImageEditorFields(const Context &context);
void appendImageOutputFields(const Context &context);
void appendNoteFields(const Context &context);
void appendPromptProcessorFields(const Context &context);
void appendTranslatorFields(const Context &context);
void appendPromptSanitizerFields(const Context &context);
void appendVideoPromptProcessorFields(const Context &context);
void appendPromptAnalyzerFields(const Context &context);
void appendImageAnalyzerFields(const Context &context);
void appendDataReaderFields(const Context &context);
void appendPromptSequenceEditorFields(const Context &context);
void appendImageSequenceGeneratorFields(const Context &context);
void appendGeminiChatFields(const Context &context);
void appendIconConverterFields(const Context &context);
void appendThreeDViewerFields(const Context &context);
void appendThreeDGeneratorFields(const Context &context);
void appendBatchPrepareFields(const Context &context);
void appendFallbackFields(const Context &context);
} // namespace Canvas::Layout
