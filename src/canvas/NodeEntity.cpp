#include "NodeEntity.h"
#include <algorithm>
#include <cmath>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QVariant>
#include "services/ImageGenerationMetadata.h"

namespace Canvas {
void NodeEntity::setImagePathA(const std::string& path){
    if(m_imagePathA==path)return;
    m_imagePathA=path;
    syncVisualOutputType();
    if(m_kind==NodeKind::ImageViewer){
        setProperty("viewer_ocr_text","");
        const auto metadata=Services::imageGenerationMetadata(QString::fromStdString(path));
        setProperty("image_generation_metadata",QJsonDocument(metadata).toJson(QJsonDocument::Compact).toStdString());
    }
    markDirty();
}

void NodeEntity::setOutputImagePath(const std::string& path) {
    if(m_outputImagePath==path)return;
    m_outputImagePath=path;
    syncVisualOutputType();
    markDirty();
}

void NodeEntity::syncVisualOutputType() {
    const bool input=m_kind==NodeKind::ImageInput || m_kind==NodeKind::ImageViewer;
    if(!input && m_kind!=NodeKind::ImageOutput && m_kind!=NodeKind::ImageEditor)return;
    const auto path=QString::fromStdString(input?m_imagePathA:m_outputImagePath);
    bool vector=path.endsWith(".svg",Qt::CaseInsensitive) &&
        (m_kind!=NodeKind::ImageInput || getImageInputMode()==0);
    if(vector && m_kind==NodeKind::ImageInput) {
        for(const auto& file:getBatchFiles())
            if(!QString::fromStdString(file).endsWith(".svg",Qt::CaseInsensitive)){vector=false;break;}
    }
    for(const auto* id : {"out_image","out_generated","out_sequence"}) {
        if(auto* port=findPort(id);port && port->direction==PortDirection::Output) {
            const auto type=vector?PortDataType::Svg:PortDataType::Image;
            if(port->dataType!=type){port->dataType=type;markDirty();}
        }
    }
}

NodeEntity::NodeEntity(EntityId id, NodeKind kind, const std::string &title, const Rect &bounds,
                       const DirectX::XMFLOAT4 &headerColor)
    : CanvasEntity(id, EntityType::Node, bounds), m_kind(kind), m_headerColor(headerColor),
      m_expandedHeight(bounds.height > 60.0f ? bounds.height : 180.0f) {
    m_title = title;
    m_subtitle = getNodeKindName(kind);
}

void NodeEntity::setBounds(const Rect &bounds) {
    const bool resized = m_bounds.width != bounds.width || m_bounds.height != bounds.height;
    CanvasEntity::setBounds(bounds);
    if (resized) {
        if (!m_isCollapsed) m_expandedHeight = bounds.height;
        updatePortLayout();
        markDirty();
    }
}

void NodeEntity::setSize(float w, float h) {
    setBounds({m_bounds.x, m_bounds.y, w, h});
}

Point2D NodeEntity::minimumSize() const {
    switch (m_kind) {
    case NodeKind::ImageEditor: return {1260.f, 960.f};
    case NodeKind::ImageOutput: return {640.f, 960.f};
    case NodeKind::TextInput: return {640.f, 480.f};
    case NodeKind::ImageViewer: return {640.f, 520.f};
    case NodeKind::MediaViewer: return {640.f, 730.f};
    case NodeKind::ImageInput: return {640.f, 960.f};
    case NodeKind::DataReader: return {360.f, 420.f};
    case NodeKind::IconConverter: return {640.f, 540.f};
    case NodeKind::Note: return {640.f, 780.f};
    case NodeKind::GeminiChat: return {640.f, 960.f}; // AI Chat
    case NodeKind::PromptProcessor: return {540.f, 480.f};
    case NodeKind::ThreeDGenerator: return {440.f, 660.f}; // room for the provider row and the Hy3D options
    default: return {220.f, getHeaderHeight() + 70.f};
    }
}

std::string NodeEntity::getNodeKindName(NodeKind kind) {
    switch (kind) {
    case NodeKind::TextInput:
        return "Text Input";
    case NodeKind::ImageInput:
        return "Image Input";
    case NodeKind::ImageViewer:
        return "Image Viewer";
    case NodeKind::MediaViewer:
        return "Media Viewer";
    case NodeKind::PromptProcessor:
        return "Prompt Processor";
    case NodeKind::VideoPromptProcessor:
        return "Video Prompt Processor";
    case NodeKind::ImageOutput:
        return "Image Output";
    case NodeKind::VideoOutput:
        return "Video Output";
    case NodeKind::ImageEditor:
        return "AI Image Editor";
    case NodeKind::ImageSequenceGenerator:
        return "Image Sequence Generator";
    case NodeKind::PromptSequenceEditor:
        return "Prompt Sequence Editor";
    case NodeKind::PromptAnalyzer:
        return "Prompt Analyzer";
    case NodeKind::CharacterCard:
        return "Character Card";
    case NodeKind::CharacterGenerator:
        return "Character Generator";
    case NodeKind::CharacterAnalyzer:
        return "Character Analyzer";
    case NodeKind::PoseCreator:
        return "Pose Creator";
    case NodeKind::ImageAnalyzer:
        return "Image Analyzer";
    case NodeKind::Translator:
        return "Translator";
    case NodeKind::GeminiChat:
        return "AI Chat";
    case NodeKind::ScriptGenerator:
        return "Script Generator";
    case NodeKind::ScriptViewer:
        return "Script Viewer";
    case NodeKind::VideoEditor:
        return "Video Editor";
    case NodeKind::ThreeDGenerator:
        return "3D Generation";
    case NodeKind::DataReader:
        return "Data Reader";
    case NodeKind::DataProtection:
        return "Data Protection / Lounge";
    case NodeKind::Note:
        return "Note";
    case NodeKind::RerouteDot:
        return "Reroute";
    case NodeKind::PromptSanitizer:
        return "Prompt Sanitizer";
    case NodeKind::ComfyWorkflow:
        return "ComfyUI Workflow";
    case NodeKind::ThreeDViewer:
        return "3D Viewer";
    case NodeKind::BatchPrepare:
        return "Batch Prepare";
    case NodeKind::IconConverter:
        return "Icon Converter";
    case NodeKind::Custom:
        return "Custom Node";
    default:
        return "Node";
    }
}

DirectX::XMFLOAT4 NodeEntity::getDefaultHeaderColor(NodeKind kind) {
    if (kind == NodeKind::GeminiChat) {
        return {0.063f, 0.725f, 0.506f, 1.0f}; // Emerald #10b981
    }
    if (kind == NodeKind::PromptSanitizer) {
        return {0.031f, 0.569f, 0.698f, 1.0f}; // Cyan #0891b2
    }
    if (kind == NodeKind::Translator) {
        return {0.145f, 0.388f, 0.922f, 1.0f}; // Blue #2563eb
    }
    if (kind == NodeKind::PromptAnalyzer) {
        return {0.549f, 0.337f, 0.898f, 1.0f}; // Violet #8b5cf6
    }
    if (kind == NodeKind::ImageAnalyzer) {
        return {0.851f, 0.467f, 0.024f, 1.0f}; // Amber #d97706
    }
    if (kind == NodeKind::DataReader) {
        return {0.051f, 0.600f, 0.450f, 1.0f}; // Teal #0d9488
    }
    if (kind == NodeKind::Note) {
        return {0.840f, 0.600f, 0.150f, 1.0f}; // Goldenrod #d99b26
    }
    if (kind == NodeKind::RerouteDot) {
        return {0.388f, 0.400f, 0.945f, 1.0f}; // Indigo #6366f1
    }
    if (kind == NodeKind::PromptSequenceEditor) {
        return {0.659f, 0.333f, 0.969f, 1.0f}; // Purple/Fuchsia #a855f7
    }
    if (kind == NodeKind::ImageSequenceGenerator) {
        return {0.882f, 0.282f, 0.545f, 1.0f}; // Rose #e11d48
    }
    if (kind == NodeKind::ThreeDGenerator) {
        return {0.851f, 0.467f, 0.024f, 1.0f}; // Amber / Gold #d97706
    }
    if (kind == NodeKind::ThreeDViewer) {
        return {0.051f, 0.600f, 0.450f, 1.0f}; // Teal #0d9488
    }
    if (kind == NodeKind::BatchPrepare) {
        return {0.490f, 0.231f, 0.933f, 1.0f}; // Violet #7c3aed
    }
    if (kind == NodeKind::IconConverter) {
        return {0.082f, 0.502f, 0.239f, 1.0f}; // Green #15803d
    }
    // Unified dark slate / grey header matching the original design
    return {0.18f, 0.22f, 0.29f, 1.0f};
}

void NodeEntity::setCollapsed(bool col) {
    if (m_isCollapsed == col)
        return;
    m_isCollapsed = col;
    if (m_isCollapsed) {
        m_expandedHeight = m_bounds.height;
        m_bounds.height = m_kind==NodeKind::RerouteDot ? m_headerHeight : NodeHeaderLayout(m_bounds.width, headerHostControls()).height();
    } else {
        m_bounds.height = m_expandedHeight;
    }
    updatePortLayout();
}

} // namespace Canvas
