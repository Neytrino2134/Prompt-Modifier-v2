#include "debug/IdleCpuProfiler.h"
#include "NodeLayout.h"
#include "NodeLayoutFamilies.h"
#include "../core/text/TextNodeStates.h"
#include <QFont>
#include <QGuiApplication>
#include <algorithm>

namespace Canvas {

std::vector<NodeTextFieldSpec> NodeLayout::getTextFields(const NodeEntity &node) {
    PM_CPU_SCOPE("NodeLayout::getTextFields");
    std::vector<NodeTextFieldSpec> fields;
    if (node.isCollapsed())
        return fields;

    const Layout::Context context(node, fields);
    switch (node.getKind()) {
    case NodeKind::TextInput:
        Layout::appendTextInputFields(context);
        break;
    case NodeKind::ImageEditor:
        Layout::appendImageEditorFields(context);
        break;
    case NodeKind::ImageOutput:
        Layout::appendImageOutputFields(context);
        break;
    case NodeKind::Note:
        Layout::appendNoteFields(context);
        break;
    case NodeKind::PromptProcessor:
        Layout::appendPromptProcessorFields(context);
        break;
    case NodeKind::Translator:
        Layout::appendTranslatorFields(context);
        break;
    case NodeKind::PromptSanitizer:
        Layout::appendPromptSanitizerFields(context);
        break;
    case NodeKind::VideoPromptProcessor:
        Layout::appendVideoPromptProcessorFields(context);
        break;
    case NodeKind::PromptAnalyzer:
        Layout::appendPromptAnalyzerFields(context);
        break;
    case NodeKind::ImageAnalyzer:
        Layout::appendImageAnalyzerFields(context);
        break;
    case NodeKind::DataReader:
        Layout::appendDataReaderFields(context);
        break;
    case NodeKind::PromptSequenceEditor:
        Layout::appendPromptSequenceEditorFields(context);
        break;
    case NodeKind::ImageSequenceGenerator:
        Layout::appendImageSequenceGeneratorFields(context);
        break;
    case NodeKind::GeminiChat:
        Layout::appendGeminiChatFields(context);
        break;
    case NodeKind::ImageInput:
        Layout::appendImageInputFields(context);
        break;
    case NodeKind::ImageViewer:
    case NodeKind::MediaViewer:
    case NodeKind::ComfyWorkflow:
    case NodeKind::RerouteDot:
    case NodeKind::ThreeDViewer:
        Layout::appendThreeDViewerFields(context);
        break;
    case NodeKind::ThreeDGenerator:
        Layout::appendThreeDGeneratorFields(context);
        break;
    case NodeKind::BatchPrepare:
        Layout::appendBatchPrepareFields(context);
        break;
    default:
        Layout::appendFallbackFields(context);
        break;
    }

    return fields;
}

std::optional<NodeTextFieldSpec> NodeLayout::hitTestTextField(const NodeEntity &node,
                                                              const QPointF &nodeLocalPos) {
    auto fields = getTextFields(node);
    for (const auto &f : fields) {
        if (f.bounds.contains(nodeLocalPos)) {
            return f;
        }
    }
    return std::nullopt;
}

std::optional<NodeTextFieldSpec> NodeLayout::findTextField(const NodeEntity &node,
                                                           const std::string &fieldKey) {
    auto fields = getTextFields(node);
    for (const auto &f : fields) {
        if (f.fieldKey == fieldKey) {
            return f;
        }
    }
    return std::nullopt;
}

} // namespace Canvas
