#include "NodeEntity.h"
#include <algorithm>
#include <cmath>

namespace Canvas {

NodeEntity::NodeEntity(
    EntityId id,
    NodeKind kind,
    const std::string& title,
    const Rect& bounds,
    const DirectX::XMFLOAT4& headerColor
) : CanvasEntity(id, EntityType::Custom, bounds),
    m_kind(kind),
    m_headerColor(headerColor),
    m_expandedHeight(bounds.height > 60.0f ? bounds.height : 180.0f) {
    m_title = title;
    m_subtitle = getNodeKindName(kind);
}

std::string NodeEntity::getNodeKindName(NodeKind kind) {
    switch (kind) {
        case NodeKind::TextInput:              return "Text Input";
        case NodeKind::ImageInput:             return "Image Input";
        case NodeKind::MediaViewer:            return "Media Viewer";
        case NodeKind::PromptProcessor:        return "Prompt Processor";
        case NodeKind::VideoPromptProcessor:   return "Video Prompt Processor";
        case NodeKind::ImageOutput:            return "Image Output";
        case NodeKind::VideoOutput:            return "Video Output";
        case NodeKind::ImageEditor:            return "AI Image Editor";
        case NodeKind::ImageSequenceGenerator: return "Image Sequence Generator";
        case NodeKind::PromptSequenceEditor:   return "Prompt Sequence Editor";
        case NodeKind::PromptAnalyzer:         return "Prompt Analyzer";
        case NodeKind::CharacterCard:          return "Character Card";
        case NodeKind::CharacterGenerator:     return "Character Generator";
        case NodeKind::CharacterAnalyzer:      return "Character Analyzer";
        case NodeKind::PoseCreator:            return "Pose Creator";
        case NodeKind::ImageAnalyzer:          return "Image Analyzer";
        case NodeKind::Translator:             return "Translator";
        case NodeKind::GeminiChat:             return "Gemini Chat";
        case NodeKind::ScriptGenerator:        return "Script Generator";
        case NodeKind::ScriptViewer:           return "Script Viewer";
        case NodeKind::VideoEditor:            return "Video Editor";
        case NodeKind::ThreeDGenerator:        return "3D Generation";
        case NodeKind::DataReader:             return "Data Reader";
        case NodeKind::DataProtection:         return "Data Protection / Lounge";
        case NodeKind::Note:                   return "Note";
        case NodeKind::RerouteDot:             return "Reroute";
        case NodeKind::Custom:                 return "Custom Node";
        default:                               return "Node";
    }
}

DirectX::XMFLOAT4 NodeEntity::getDefaultHeaderColor(NodeKind kind) {
    switch (kind) {
        case NodeKind::TextInput:              return {0.0f, 0.55f, 0.85f, 1.0f};  // Vibrant Cyan-Blue
        case NodeKind::ImageInput:             return {0.6f, 0.25f, 0.85f, 1.0f};  // Purple
        case NodeKind::MediaViewer:            return {0.2f, 0.55f, 0.75f, 1.0f};  // Blue-Grey
        case NodeKind::PromptProcessor:        return {0.95f, 0.55f, 0.05f, 1.0f}; // Amber Gold
        case NodeKind::VideoPromptProcessor:   return {0.9f, 0.45f, 0.15f, 1.0f};  // Orange
        case NodeKind::ImageOutput:            return {0.15f, 0.75f, 0.45f, 1.0f}; // Emerald
        case NodeKind::VideoOutput:            return {0.85f, 0.2f, 0.35f, 1.0f};  // Crimson
        case NodeKind::ImageEditor:            return {0.85f, 0.35f, 0.15f, 1.0f}; // Coral / Sunset Orange
        case NodeKind::ImageSequenceGenerator: return {0.7f, 0.3f, 0.8f, 1.0f};   // Violet
        case NodeKind::PromptSequenceEditor:   return {0.3f, 0.6f, 0.9f, 1.0f};   // Sky Blue
        case NodeKind::PromptAnalyzer:         return {0.5f, 0.4f, 0.85f, 1.0f};  // Lavender
        case NodeKind::CharacterCard:          return {0.85f, 0.25f, 0.45f, 1.0f}; // Rose
        case NodeKind::CharacterGenerator:     return {0.9f, 0.3f, 0.6f, 1.0f};   // Magenta
        case NodeKind::CharacterAnalyzer:      return {0.75f, 0.35f, 0.65f, 1.0f}; // Pink
        case NodeKind::PoseCreator:            return {0.3f, 0.7f, 0.7f, 1.0f};   // Cyan-Teal
        case NodeKind::ImageAnalyzer:          return {0.35f, 0.35f, 0.9f, 1.0f};  // Indigo
        case NodeKind::Translator:             return {0.1f, 0.65f, 0.75f, 1.0f};  // Teal
        case NodeKind::GeminiChat:             return {0.4f, 0.5f, 0.95f, 1.0f};  // Royal Blue
        case NodeKind::ScriptGenerator:        return {0.2f, 0.7f, 0.55f, 1.0f};  // Mint Green
        case NodeKind::ScriptViewer:           return {0.25f, 0.6f, 0.5f, 1.0f};  // Sea Green
        case NodeKind::VideoEditor:            return {0.8f, 0.3f, 0.25f, 1.0f};  // Rust
        case NodeKind::ThreeDGenerator:        return {0.1f, 0.7f, 0.9f, 1.0f};   // Neon Blue
        case NodeKind::DataReader:             return {0.5f, 0.55f, 0.65f, 1.0f}; // Slate
        case NodeKind::DataProtection:         return {0.35f, 0.45f, 0.55f, 1.0f}; // Dark Slate
        case NodeKind::Note:                   return {0.85f, 0.75f, 0.2f, 1.0f};  // Yellow Note
        case NodeKind::RerouteDot:             return {0.3f, 0.35f, 0.4f, 1.0f};  // Slate Grey
        default:                               return {0.25f, 0.3f, 0.38f, 1.0f};
    }
}

void NodeEntity::setCollapsed(bool col) {
    if (m_isCollapsed == col) return;
    m_isCollapsed = col;
    if (m_isCollapsed) {
        m_expandedHeight = m_bounds.height;
        m_bounds.height = m_headerHeight;
    } else {
        m_bounds.height = m_expandedHeight;
    }
    updatePortLayout();
}

void NodeEntity::addInputPort(const std::string& portId, const std::string& name, PortDataType type) {
    NodePort port;
    port.id = portId;
    port.name = name;
    port.dataType = type;
    port.direction = PortDirection::Input;
    m_inputPorts.push_back(port);
    updatePortLayout();
}

void NodeEntity::addOutputPort(const std::string& portId, const std::string& name, PortDataType type) {
    NodePort port;
    port.id = portId;
    port.name = name;
    port.dataType = type;
    port.direction = PortDirection::Output;
    m_outputPorts.push_back(port);
    updatePortLayout();
}

NodePort* NodeEntity::findPort(const std::string& portId) {
    for (auto& p : m_inputPorts) {
        if (p.id == portId) return &p;
    }
    for (auto& p : m_outputPorts) {
        if (p.id == portId) return &p;
    }
    return nullptr;
}

const NodePort* NodeEntity::findPort(const std::string& portId) const {
    for (const auto& p : m_inputPorts) {
        if (p.id == portId) return &p;
    }
    for (const auto& p : m_outputPorts) {
        if (p.id == portId) return &p;
    }
    return nullptr;
}

void NodeEntity::updatePortLayout() {
    float startY = m_headerHeight + 20.0f;
    float stepY = 28.0f;

    if (m_kind == NodeKind::RerouteDot) {
        // Minimal dot socket centered
        if (!m_inputPorts.empty()) {
            m_inputPorts[0].localPos = DirectX::XMFLOAT2(0.0f, m_bounds.height * 0.5f);
        }
        if (!m_outputPorts.empty()) {
            m_outputPorts[0].localPos = DirectX::XMFLOAT2(m_bounds.width, m_bounds.height * 0.5f);
        }
        return;
    }

    // Input ports aligned on the left edge
    for (size_t i = 0; i < m_inputPorts.size(); ++i) {
        float py = m_isCollapsed ? (m_headerHeight * 0.5f) : (startY + i * stepY);
        m_inputPorts[i].localPos = DirectX::XMFLOAT2(0.0f, py);
    }

    // Output ports aligned on the right edge
    for (size_t i = 0; i < m_outputPorts.size(); ++i) {
        float py = m_isCollapsed ? (m_headerHeight * 0.5f) : (startY + i * stepY);
        m_outputPorts[i].localPos = DirectX::XMFLOAT2(m_bounds.width, py);
    }
}

Point2D NodeEntity::getPortWorldPosition(const std::string& portId) const {
    const NodePort* port = findPort(portId);
    if (!port) {
        return Point2D{m_bounds.x, m_bounds.y};
    }
    return Point2D{m_bounds.x + port->localPos.x, m_bounds.y + port->localPos.y};
}

const NodePort* NodeEntity::hitTestPort(float worldX, float worldY, float hitRadius) const {
    float localX = worldX - m_bounds.x;
    float localY = worldY - m_bounds.y;

    for (const auto& p : m_inputPorts) {
        float dx = localX - p.localPos.x;
        float dy = localY - p.localPos.y;
        if (std::sqrt(dx * dx + dy * dy) <= (p.radius + hitRadius)) {
            return &p;
        }
    }

    for (const auto& p : m_outputPorts) {
        float dx = localX - p.localPos.x;
        float dy = localY - p.localPos.y;
        if (std::sqrt(dx * dx + dy * dy) <= (p.radius + hitRadius)) {
            return &p;
        }
    }

    return nullptr;
}

} // namespace Canvas
