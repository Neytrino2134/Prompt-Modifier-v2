#include "NodeEntity.h"
#include <algorithm>
#include <cmath>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>

namespace Canvas {

NodeEntity::NodeEntity(
    EntityId id,
    NodeKind kind,
    const std::string& title,
    const Rect& bounds,
    const DirectX::XMFLOAT4& headerColor
) : CanvasEntity(id, EntityType::Node, bounds),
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
        case NodeKind::ImageViewer:            return "Image Viewer";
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
        case NodeKind::PromptSanitizer:        return "Prompt Sanitizer";
        case NodeKind::ComfyWorkflow:          return "ComfyUI Workflow";
        case NodeKind::Custom:                 return "Custom Node";
        default:                               return "Node";
    }
}

DirectX::XMFLOAT4 NodeEntity::getDefaultHeaderColor(NodeKind kind) {
    if (kind == NodeKind::GeminiChat) {
        return {0.063f, 0.725f, 0.506f, 1.0f}; // Emerald #10b981
    }
    if (kind == NodeKind::PromptProcessor) {
        return {0.388f, 0.400f, 0.945f, 1.0f}; // Indigo #6366f1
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
    // Unified dark slate / grey header matching the original design
    return {0.18f, 0.22f, 0.29f, 1.0f};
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
    if (auto* existing = findPort(portId)) {
        existing->name = name;
        existing->dataType = type;
        return;
    }
    NodePort port;
    port.id = portId;
    port.name = name;
    port.dataType = type;
    port.direction = PortDirection::Input;
    m_inputPorts.push_back(port);
    updatePortLayout();
}

void NodeEntity::addOutputPort(const std::string& portId, const std::string& name, PortDataType type) {
    if (auto* existing = findPort(portId)) {
        existing->name = name;
        existing->dataType = type;
        return;
    }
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

    if (m_isCollapsed) {
        for (size_t i = 0; i < m_inputPorts.size(); ++i) {
            m_inputPorts[i].localPos = DirectX::XMFLOAT2(0.0f, m_headerHeight * 0.5f);
        }
        for (size_t i = 0; i < m_outputPorts.size(); ++i) {
            m_outputPorts[i].localPos = DirectX::XMFLOAT2(m_bounds.width, m_headerHeight * 0.5f);
        }
        return;
    }

    // Input ports aligned on the left edge
    if (m_inputPorts.size() == 1) {
        m_inputPorts[0].localPos = DirectX::XMFLOAT2(0.0f, m_headerHeight + (m_bounds.height - m_headerHeight) * 0.5f);
    } else if (m_inputPorts.size() > 1) {
        float availableH = m_bounds.height - m_headerHeight - 24.0f;
        float step = availableH / static_cast<float>(m_inputPorts.size() - 1);
        for (size_t i = 0; i < m_inputPorts.size(); ++i) {
            float py = m_headerHeight + 12.0f + i * step;
            m_inputPorts[i].localPos = DirectX::XMFLOAT2(0.0f, py);
        }
    }

    // Output ports aligned on the right edge
    if (m_outputPorts.size() == 1) {
        m_outputPorts[0].localPos = DirectX::XMFLOAT2(m_bounds.width, m_headerHeight + (m_bounds.height - m_headerHeight) * 0.5f);
    } else if (m_outputPorts.size() > 1) {
        float availableH = m_bounds.height - m_headerHeight - 24.0f;
        float step = availableH / static_cast<float>(m_outputPorts.size() - 1);
        for (size_t i = 0; i < m_outputPorts.size(); ++i) {
            float py = m_headerHeight + 12.0f + i * step;
            m_outputPorts[i].localPos = DirectX::XMFLOAT2(m_bounds.width, py);
        }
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

std::vector<std::pair<QRectF, QString>> NodeEntity::computeGridSliceRects() const {
    std::vector<std::pair<QRectF, QString>> result;
    int rows = getGridRows();
    int cols = getGridCols();
    float bx = getCropX();
    float by = getCropY();
    float bw = getCropW();
    float bh = getCropH();

    float cellW = bw / static_cast<float>(cols);
    float cellH = bh / static_cast<float>(rows);

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            float cx = bx + c * cellW;
            float cy = by + r * cellH;
            QString label = QString("r%1c%2").arg(r + 1).arg(c + 1);
            result.push_back({QRectF(cx, cy, cellW, cellH), label});
        }
    }
    return result;
}

std::vector<QRectF> NodeEntity::getFrames() const {
    std::vector<QRectF> frames;
    std::string jsonStr = getProperty("frames_config", "");
    if (jsonStr.empty()) {
        frames.push_back(QRectF(0.1, 0.1, 0.8, 0.8));
        return frames;
    }
    auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr));
    if (doc.isArray()) {
        for (const auto& val : doc.array()) {
            auto obj = val.toObject();
            frames.emplace_back(
                obj["x"].toDouble(0.1),
                obj["y"].toDouble(0.1),
                obj["w"].toDouble(0.8),
                obj["h"].toDouble(0.8)
            );
        }
    }
    if (frames.empty()) {
        frames.push_back(QRectF(0.1, 0.1, 0.8, 0.8));
    }
    return frames;
}

void NodeEntity::setFrames(const std::vector<QRectF>& frames) {
    QJsonArray arr;
    for (const auto& f : frames) {
        QJsonObject obj;
        obj["x"] = f.x();
        obj["y"] = f.y();
        obj["w"] = f.width();
        obj["h"] = f.height();
        arr.append(obj);
    }
    setProperty("frames_config", QJsonDocument(arr).toJson(QJsonDocument::Compact).toStdString());
    markDirty();
}

void NodeEntity::addFrame(const QRectF& r) {
    auto frames = getFrames();
    frames.push_back(r);
    setFrames(frames);
    m_selectedFrameIndex = static_cast<int>(frames.size() - 1);
    markDirty();
}

void NodeEntity::deleteSelectedFrame() {
    auto frames = getFrames();
    if (frames.size() <= 1) return; // Keep at least 1 frame
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(frames.size())) {
        frames.erase(frames.begin() + m_selectedFrameIndex);
        if (m_selectedFrameIndex >= static_cast<int>(frames.size())) {
            m_selectedFrameIndex = static_cast<int>(frames.size()) - 1;
        }
        setFrames(frames);
        markDirty();
    }
}

void NodeEntity::duplicateSelectedFrame() {
    auto frames = getFrames();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(frames.size())) {
        QRectF cur = frames[m_selectedFrameIndex];
        QRectF dup(std::min(0.8, cur.x() + 0.05), std::min(0.8, cur.y() + 0.05), cur.width(), cur.height());
        frames.push_back(dup);
        setFrames(frames);
        m_selectedFrameIndex = static_cast<int>(frames.size() - 1);
        markDirty();
    }
}

void NodeEntity::clearAllFrames() {
    std::vector<QRectF> single = { QRectF(0.1, 0.1, 0.8, 0.8) };
    setFrames(single);
    m_selectedFrameIndex = 0;
    markDirty();
}

std::vector<std::pair<QRectF, QString>> NodeEntity::computeFrameSliceRects() const {
    std::vector<std::pair<QRectF, QString>> result;
    auto frames = getFrames();
    for (size_t i = 0; i < frames.size(); ++i) {
        result.push_back({frames[i], QString("frame_%1").arg(i + 1)});
    }
    return result;
}

std::vector<std::string> NodeEntity::getGallerySources() const {
    std::vector<std::string> sources;
    std::string jsonStr = getProperty("gallery_sources", "");
    if (!jsonStr.empty()) {
        auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr));
        if (doc.isArray()) {
            for (const auto& v : doc.array()) {
                sources.push_back(v.toString().toStdString());
            }
        }
    }
    if (sources.empty() && !m_imagePathA.empty()) {
        sources.push_back(m_imagePathA);
    }
    return sources;
}

void NodeEntity::setGallerySources(const std::vector<std::string>& srcs) {
    QJsonArray arr;
    for (const auto& s : srcs) {
        arr.append(QString::fromStdString(s));
    }
    setProperty("gallery_sources", QJsonDocument(arr).toJson(QJsonDocument::Compact).toStdString());
    if (!srcs.empty()) {
        int idx = std::clamp(getGalleryIndex(), 0, static_cast<int>(srcs.size()) - 1);
        setGalleryIndex(idx);
        setImagePathA(srcs[idx]);
    } else {
        setGalleryIndex(0);setImagePathA("");
    }
    markDirty();
}

void NodeEntity::addGallerySource(const std::string& src) {
    auto sources = getGallerySources();
    sources.push_back(src);
    setGallerySources(sources);
}

void NodeEntity::cycleGallery(int step) {
    auto sources = getGallerySources();
    if (sources.empty()) return;
    int cur = getGalleryIndex();
    const auto size=static_cast<long long>(sources.size());
    int next = static_cast<int>(((static_cast<long long>(cur)+step)%size+size)%size);
    setGalleryIndex(next);
    setImagePathA(sources[next]);
    markDirty();
}

} // namespace Canvas
