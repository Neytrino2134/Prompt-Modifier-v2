#include "debug/IdleCpuProfiler.h"
#include "NodeLayout.h"
#include "ImageViewerLayout.h"
#include "app/Localization.h"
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
    case NodeKind::IconConverter:
        Layout::appendIconConverterFields(context);
        break;
    case NodeKind::ImageViewer:
        if(ImageViewerLayout(node).details.height()>80){
            NodeTextFieldSpec spec;spec.fieldKey="viewer_prompt";spec.bounds=ImageViewerLayout(node).field;
            spec.readOnly=true;spec.font=Layout::makeNodeFont(8.f,QFont::Normal);
            spec.padding=QMarginsF(8,6,20,6);spec.placeholder="Original prompt unavailable";fields.push_back(spec);
        }
        break;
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

    if(NodePresentation::simple()) {
        std::erase_if(fields,[](const auto& field){return field.fieldKey=="asset_name";});
        const bool image=!node.getOutputImagePath().empty() || !node.getImagePathA().empty() ||
            node.getKind()==NodeKind::ImageInput || node.getKind()==NodeKind::ImageOutput ||
            node.getKind()==NodeKind::ImageEditor || node.getKind()==NodeKind::ImageViewer;
        const float top=node.getHeaderHeight()+8;
        const float available=std::max(12.f,node.getBounds().height-top-12);
        const float start=top+(image && !fields.empty()?available*.55f:0.f);
        const float height=std::max(12.f,node.getBounds().height-start-12);
        for(size_t i=0;i<fields.size();++i)
            fields[i].bounds=QRectF(10,start+i*height/fields.size(),node.getBounds().width-20,
                                  std::max(8.f,height/fields.size()-4));
    }
    for(auto& field:fields) {
        if((node.getKind()==NodeKind::TextInput||node.getKind()==NodeKind::ImageEditor)&&field.multiline) {
            field.wrap=true;field.padding.setRight(field.padding.right()+12);
        }
        // The asset name keeps its size when the canvas is zoomed out; only the user font setting applies.
        field.font.setPointSizeF(field.font.pointSizeF()*(field.fieldKey=="asset_name"?NodePresentation::fieldPointSize/9.5f:NodePresentation::fieldScale()));
        field.placeholder=UI::I18n::text(field.placeholder);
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
