#include "NodeEntity.h"
#include <algorithm>
#include <cmath>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QVariant>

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
        case NodeKind::ThreeDViewer:           return "3D Viewer";
        case NodeKind::BatchPrepare:           return "Batch Prepare";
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
    if (kind == NodeKind::ThreeDGenerator) {
        return {0.851f, 0.467f, 0.024f, 1.0f}; // Amber / Gold #d97706
    }
    if (kind == NodeKind::ThreeDViewer) {
        return {0.051f, 0.600f, 0.450f, 1.0f}; // Teal #0d9488
    }
    if (kind == NodeKind::BatchPrepare) {
        return {0.490f, 0.231f, 0.933f, 1.0f}; // Violet #7c3aed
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

std::string NodeEntity::getImageInputSetting(const std::string& key,const std::string& fallback) const {
    if(getImageInputMode()==4 && isIndividualGridSettings() && m_selectedBatchIndex>=0 && m_selectedBatchIndex<int(m_batchFiles.size())) {
        const auto map=QJsonDocument::fromJson(QByteArray::fromStdString(getProperty("batch_file_settings","{}"))).object();
        const auto value=map[QString::fromStdString(m_batchFiles[m_selectedBatchIndex])].toObject()[QString::fromStdString(key)];
        if(!value.isUndefined() && !value.isNull())return value.toVariant().toString().toStdString();
    }
    return getProperty(key,fallback);
}
void NodeEntity::setImageInputSetting(const std::string& key,const std::string& value) {
    if(getImageInputMode()==4 && isIndividualGridSettings() && m_selectedBatchIndex>=0 && m_selectedBatchIndex<int(m_batchFiles.size())) {
        auto map=QJsonDocument::fromJson(QByteArray::fromStdString(getProperty("batch_file_settings","{}"))).object();
        const auto path=QString::fromStdString(m_batchFiles[m_selectedBatchIndex]);auto settings=map[path].toObject();
        settings[QString::fromStdString(key)]=QString::fromStdString(value);map[path]=settings;
        setProperty("batch_file_settings",QJsonDocument(map).toJson(QJsonDocument::Compact).toStdString());
    } else setProperty(key,value);
}
void NodeEntity::applyCurrentGridToAll() {
    QJsonObject settings;
    for(const auto* key:{"grid_rows","grid_cols","crop_x","crop_y","crop_w","crop_h","border_thickness_enabled","grid_border_width","grid_border_mode","custom_dividers_enabled","grid_col_dividers","grid_row_dividers"}) {
        const auto value=getImageInputSetting(key,getProperty(key));
        if(!value.empty())settings[key]=QString::fromStdString(value);
    }
    QJsonObject map;for(const auto& path:m_batchFiles)map[QString::fromStdString(path)]=settings;
    for(auto i=settings.begin();i!=settings.end();++i)setProperty(i.key().toStdString(),i.value().toString().toStdString());
    setProperty("batch_file_settings",QJsonDocument(map).toJson(QJsonDocument::Compact).toStdString());markDirty();
}
void NodeEntity::resetGridForCurrent() {
    setCropBounds(0,0,1,1);setGridRows(2);setGridCols(2);setBorderThicknessEnabled(false);setCustomDividersEnabled(false);markDirty();
}
void NodeEntity::resetGridForAll() {
    setProperty("batch_file_settings","{}");
    for(const auto& [key,value]:std::vector<std::pair<std::string,std::string>>{{"grid_rows","2"},{"grid_cols","2"},{"crop_x","0"},{"crop_y","0"},{"crop_w","1"},{"crop_h","1"},{"border_thickness_enabled","0"},{"custom_dividers_enabled","0"}})setProperty(key,value);
    markDirty();
}

std::vector<std::pair<QRectF, QString>> NodeEntity::computeGridSliceRects() const {
    std::vector<std::pair<QRectF, QString>> result;
    int rows = getGridRows();
    int cols = getGridCols();
    float bx = getCropX();
    float by = getCropY();
    float bw = getCropW();
    float bh = getCropH();

    auto divisions=[&](int count,const char* key){
        std::vector<double> points{0.0};
        if(isCustomDividersEnabled()) {
            const auto array=QJsonDocument::fromJson(QByteArray::fromStdString(getImageInputSetting(key,"[]"))).array();
            if(array.size()==count-1)for(const auto& v:array){const auto n=v.toDouble(-1);if(std::isfinite(n) && n>0 && n<1)points.push_back(n);}
        }
        if(points.size()!=size_t(count)){points={0};for(int i=1;i<count;++i)points.push_back(double(i)/count);}
        std::sort(points.begin(),points.end());
        if(std::adjacent_find(points.begin(),points.end())!=points.end()){points={0};for(int i=1;i<count;++i)points.push_back(double(i)/count);}
        points.push_back(1.0);return points;
    };
    const auto xs=divisions(cols,"grid_col_dividers"),ys=divisions(rows,"grid_row_dividers");
    const auto selected = getSelectedGridCells();
    for(int r=0;r<rows;++r)for(int c=0;c<cols;++c) {
        int cellIdx = r * cols + c;
        if (!selected.empty() && std::find(selected.begin(), selected.end(), cellIdx) == selected.end()) {
            continue;
        }
        result.push_back({QRectF(bx+xs[c]*bw,by+ys[r]*bh,(xs[c+1]-xs[c])*bw,(ys[r+1]-ys[r])*bh),QString("r%1c%2").arg(r+1).arg(c+1)});
    }
    return result;
}

std::vector<int> NodeEntity::getSelectedGridCells() const {
    std::vector<int> cells;
    std::string jsonStr = getImageInputSetting("grid_selected_cells", "[]");
    auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr));
    if (doc.isArray()) {
        for (const auto& v : doc.array()) {
            if (v.isDouble()) cells.push_back(v.toInt());
        }
    }
    return cells;
}

void NodeEntity::setSelectedGridCells(const std::vector<int>& cells) {
    QJsonArray arr;
    for (int c : cells) arr.append(c);
    setImageInputSetting("grid_selected_cells", QJsonDocument(arr).toJson(QJsonDocument::Compact).toStdString());
    markDirty();
}

bool NodeEntity::isGridCellSelected(int cellIndex) const {
    auto cells = getSelectedGridCells();
    if (cells.empty()) return true;
    return std::find(cells.begin(), cells.end(), cellIndex) != cells.end();
}

void NodeEntity::toggleGridCellSelected(int cellIndex) {
    auto cells = getSelectedGridCells();
    int total = getGridRows() * getGridCols();
    if (cells.empty()) {
        for (int i = 0; i < total; ++i) {
            if (i != cellIndex) cells.push_back(i);
        }
    } else {
        auto it = std::find(cells.begin(), cells.end(), cellIndex);
        if (it != cells.end()) {
            cells.erase(it);
        } else {
            cells.push_back(cellIndex);
        }
        if (static_cast<int>(cells.size()) == total) {
            cells.clear();
        }
    }
    setSelectedGridCells(cells);
}

void NodeEntity::clearSelectedGridCells() {
    setSelectedGridCells({});
}

std::vector<NodeEntity::FrameItem> NodeEntity::getFrameItems() const {
    std::vector<FrameItem> items;
    std::string jsonStr = getProperty("frames_config", "");
    if (jsonStr.empty()) {
        FrameItem def;
        def.rect = QRectF(0.1, 0.1, 0.8, 0.8);
        def.name = "frame_1";
        items.push_back(def);
        return items;
    }
    auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr));
    if (doc.isArray()) {
        int idx = 1;
        for (const auto& val : doc.array()) {
            auto obj = val.toObject();
            FrameItem fi;
            fi.rect = QRectF(
                obj["x"].toDouble(0.1),
                obj["y"].toDouble(0.1),
                obj["w"].toDouble(0.8),
                obj["h"].toDouble(0.8)
            );
            fi.name = obj["name"].toString(QString("frame_%1").arg(idx++)).toStdString();
            fi.cols = std::clamp(obj["cols"].toInt(1), 1, 20);
            fi.rows = std::clamp(obj["rows"].toInt(1), 1, 20);
            if (obj["col_dividers"].isArray()) {
                for (const auto& cd : obj["col_dividers"].toArray()) {
                    fi.colDividers.push_back(static_cast<float>(cd.toDouble()));
                }
            }
            if (obj["row_dividers"].isArray()) {
                for (const auto& rd : obj["row_dividers"].toArray()) {
                    fi.rowDividers.push_back(static_cast<float>(rd.toDouble()));
                }
            }
            items.push_back(fi);
        }
    }
    if (items.empty()) {
        FrameItem def;
        def.rect = QRectF(0.1, 0.1, 0.8, 0.8);
        def.name = "frame_1";
        items.push_back(def);
    }
    return items;
}

void NodeEntity::setFrameItems(const std::vector<FrameItem>& items) {
    QJsonArray arr;
    for (const auto& f : items) {
        QJsonObject obj;
        obj["x"] = f.rect.x();
        obj["y"] = f.rect.y();
        obj["w"] = f.rect.width();
        obj["h"] = f.rect.height();
        if (!f.name.empty()) obj["name"] = QString::fromStdString(f.name);
        if (f.cols > 1) obj["cols"] = f.cols;
        if (f.rows > 1) obj["rows"] = f.rows;
        if (!f.colDividers.empty()) {
            QJsonArray cArr;
            for (float d : f.colDividers) cArr.append(d);
            obj["col_dividers"] = cArr;
        }
        if (!f.rowDividers.empty()) {
            QJsonArray rArr;
            for (float d : f.rowDividers) rArr.append(d);
            obj["row_dividers"] = rArr;
        }
        arr.append(obj);
    }
    setProperty("frames_config", QJsonDocument(arr).toJson(QJsonDocument::Compact).toStdString());
    markDirty();
}

std::vector<QRectF> NodeEntity::getFrames() const {
    auto items = getFrameItems();
    std::vector<QRectF> rects;
    for (const auto& item : items) {
        rects.push_back(item.rect);
    }
    return rects;
}

void NodeEntity::setFrames(const std::vector<QRectF>& frames) {
    auto existing = getFrameItems();
    std::vector<FrameItem> newItems;
    for (size_t i = 0; i < frames.size(); ++i) {
        FrameItem fi;
        if (i < existing.size()) {
            fi = existing[i];
            fi.rect = frames[i];
        } else {
            fi.rect = frames[i];
            fi.name = QString("frame_%1").arg(i + 1).toStdString();
        }
        newItems.push_back(fi);
    }
    setFrameItems(newItems);
}

void NodeEntity::addFrame(const QRectF& r) {
    auto items = getFrameItems();
    FrameItem fi;
    fi.rect = r;
    fi.name = QString("frame_%1").arg(items.size() + 1).toStdString();
    items.push_back(fi);
    setFrameItems(items);
    m_selectedFrameIndex = static_cast<int>(items.size() - 1);
    markDirty();
}

void NodeEntity::deleteSelectedFrame() {
    auto items = getFrameItems();
    if (items.size() <= 1) return;
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        items.erase(items.begin() + m_selectedFrameIndex);
        if (m_selectedFrameIndex >= static_cast<int>(items.size())) {
            m_selectedFrameIndex = static_cast<int>(items.size()) - 1;
        }
        setFrameItems(items);
        markDirty();
    }
}

void NodeEntity::duplicateSelectedFrame() {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        FrameItem copy = items[m_selectedFrameIndex];
        copy.rect = QRectF(
            std::min(0.85, copy.rect.x() + 0.05),
            std::min(0.85, copy.rect.y() + 0.05),
            copy.rect.width(),
            copy.rect.height()
        );
        copy.name = QString("%1_copy").arg(QString::fromStdString(copy.name)).toStdString();
        items.push_back(copy);
        setFrameItems(items);
        m_selectedFrameIndex = static_cast<int>(items.size() - 1);
        markDirty();
    }
}

void NodeEntity::clearAllFrames() {
    std::vector<FrameItem> single;
    FrameItem def;
    def.rect = QRectF(0.1, 0.1, 0.8, 0.8);
    def.name = "frame_1";
    single.push_back(def);
    setFrameItems(single);
    m_selectedFrameIndex = 0;
    markDirty();
}

void NodeEntity::updateSelectedFrameDimensions(float w, float h) {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        float nw = std::clamp(w, 0.05f, 1.0f - static_cast<float>(items[m_selectedFrameIndex].rect.x()));
        float nh = std::clamp(h, 0.05f, 1.0f - static_cast<float>(items[m_selectedFrameIndex].rect.y()));
        items[m_selectedFrameIndex].rect.setWidth(nw);
        items[m_selectedFrameIndex].rect.setHeight(nh);
        setFrameItems(items);
        markDirty();
    }
}

void NodeEntity::applyAspectToSelectedFrame(const std::string& aspect) {
    auto items = getFrameItems();
    if (m_selectedFrameIndex < 0 || m_selectedFrameIndex >= static_cast<int>(items.size())) return;
    auto& fi = items[m_selectedFrameIndex];
    if (aspect == "full") {
        fi.rect = QRectF(0.0, 0.0, 1.0, 1.0);
    } else {
        float ratio = 1.0f;
        if (aspect == "16:9") ratio = 9.0f / 16.0f;
        else if (aspect == "9:16") ratio = 16.0f / 9.0f;
        else if (aspect == "4:3") ratio = 3.0f / 4.0f;
        else if (aspect == "3:4") ratio = 4.0f / 3.0f;
        else if (aspect == "1:1") ratio = 1.0f;
        float newH = fi.rect.width() * ratio;
        if (fi.rect.y() + newH > 1.0) {
            newH = 1.0 - fi.rect.y();
            fi.rect.setWidth(newH / ratio);
        }
        fi.rect.setHeight(newH);
    }
    setFrameItems(items);
    markDirty();
}

void NodeEntity::updateSelectedFrameGrid(int cols, int rows) {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        items[m_selectedFrameIndex].cols = std::clamp(cols, 1, 20);
        items[m_selectedFrameIndex].rows = std::clamp(rows, 1, 20);
        items[m_selectedFrameIndex].colDividers.clear();
        items[m_selectedFrameIndex].rowDividers.clear();
        setFrameItems(items);
        markDirty();
    }
}

void NodeEntity::applyFramesPresetLayout(int rows, int cols) {
    if (rows <= 0 || cols <= 0) return;
    std::vector<FrameItem> newFrames;
    float w = 1.0f / cols;
    float h = 1.0f / rows;
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            FrameItem fi;
            fi.rect = QRectF(c * w, r * h, w, h);
            fi.name = QString("frame_%1").arg(r * cols + c + 1).toStdString();
            newFrames.push_back(fi);
        }
    }
    setFrameItems(newFrames);
    m_selectedFrameIndex = 0;
    markDirty();
}

void NodeEntity::setSelectedFrameName(const std::string& name) {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        items[m_selectedFrameIndex].name = name;
        setFrameItems(items);
        markDirty();
    }
}

std::string NodeEntity::getSelectedFrameName() const {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        return items[m_selectedFrameIndex].name;
    }
    return "";
}

std::vector<std::pair<QRectF, QString>> NodeEntity::computeFrameSliceRects() const {
    std::vector<std::pair<QRectF, QString>> result;
    auto items = getFrameItems();
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& f = items[i];
        QString framePrefix = f.name.empty() ? QString("frame_%1").arg(i + 1) : QString::fromStdString(f.name);
        int cols = std::clamp(f.cols, 1, 20);
        int rows = std::clamp(f.rows, 1, 20);
        if (cols == 1 && rows == 1) {
            result.push_back({f.rect, framePrefix});
        } else {
            std::vector<double> xs{0.0};
            if (f.colDividers.size() == size_t(cols - 1)) {
                for (float d : f.colDividers) xs.push_back(std::clamp(double(d), 0.0, 1.0));
            } else {
                for (int c = 1; c < cols; ++c) xs.push_back(double(c) / cols);
            }
            std::sort(xs.begin(), xs.end());
            xs.push_back(1.0);

            std::vector<double> ys{0.0};
            if (f.rowDividers.size() == size_t(rows - 1)) {
                for (float d : f.rowDividers) ys.push_back(std::clamp(double(d), 0.0, 1.0));
            } else {
                for (int r = 1; r < rows; ++r) ys.push_back(double(r) / rows);
            }
            std::sort(ys.begin(), ys.end());
            ys.push_back(1.0);

            for (int r = 0; r < rows; ++r) {
                for (int c = 0; c < cols; ++c) {
                    float subX = f.rect.x() + float(xs[c]) * f.rect.width();
                    float subY = f.rect.y() + float(ys[r]) * f.rect.height();
                    float subW = float(xs[c + 1] - xs[c]) * f.rect.width();
                    float subH = float(ys[r + 1] - ys[r]) * f.rect.height();
                    result.push_back({QRectF(subX, subY, subW, subH), QString("%1_r%2c%3").arg(framePrefix).arg(r + 1).arg(c + 1)});
                }
            }
        }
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
