#pragma once

#include "CanvasEntity.h"
#include "NodePort.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>

namespace Canvas {

enum class NodeKind {
    TextInput,
    ImageInput,
    ImageViewer,
    MediaViewer,
    PromptProcessor,
    VideoPromptProcessor,
    ImageOutput,
    VideoOutput,
    ImageEditor,
    ImageSequenceGenerator,
    PromptSequenceEditor,
    PromptAnalyzer,
    CharacterCard,
    CharacterGenerator,
    CharacterAnalyzer,
    PoseCreator,
    ImageAnalyzer,
    Translator,
    GeminiChat,
    ScriptGenerator,
    ScriptViewer,
    VideoEditor,
    ThreeDGenerator,
    DataReader,
    DataProtection,
    Note,
    RerouteDot,
    Custom
};

class NodeEntity : public CanvasEntity {
public:
    NodeEntity(
        EntityId id,
        NodeKind kind,
        const std::string& title,
        const Rect& bounds,
        const DirectX::XMFLOAT4& headerColor = {0.15f, 0.45f, 0.85f, 1.0f}
    );

    NodeKind getKind() const { return m_kind; }
    void setKind(NodeKind kind) { m_kind = kind; }

    const std::string& getSubtitle() const { return m_subtitle; }
    void setSubtitle(const std::string& sub) { m_subtitle = sub; }

    const DirectX::XMFLOAT4& getHeaderColor() const { return m_headerColor; }
    void setHeaderColor(const DirectX::XMFLOAT4& col) { m_headerColor = col; }

    float getHeaderHeight() const { return m_headerHeight; }
    void setHeaderHeight(float h) { m_headerHeight = h; }

    bool isCollapsed() const { return m_isCollapsed; }
    void setCollapsed(bool col);

    bool isPinned() const { return m_isPinned; }
    void setPinned(bool pin) { m_isPinned = pin; markDirty(); }

    bool isResizeGripHovered() const { return m_isResizeGripHovered; }
    void setResizeGripHovered(bool hovered) {
        if (m_isResizeGripHovered != hovered) {
            m_isResizeGripHovered = hovered;
            markDirty();
        }
    }

    bool isTextEditing() const { return m_isTextEditing; }
    void setTextEditing(bool editing) {
        if (m_isTextEditing != editing) {
            m_isTextEditing = editing;
            markDirty();
        }
    }

    // Port management
    void addInputPort(const std::string& portId, const std::string& name, PortDataType type);
    void addOutputPort(const std::string& portId, const std::string& name, PortDataType type);

    const std::vector<NodePort>& getInputPorts() const { return m_inputPorts; }
    const std::vector<NodePort>& getOutputPorts() const { return m_outputPorts; }

    NodePort* findPort(const std::string& portId);
    const NodePort* findPort(const std::string& portId) const;

    Point2D getPortWorldPosition(const std::string& portId) const;
    const NodePort* hitTestPort(float worldX, float worldY, float hitRadius = 18.0f) const;

    // Node content state & data storage
    const std::string& getContentText() const { return m_contentText; }
    void setContentText(const std::string& text) { m_contentText = text; }

    const std::string& getImagePathA() const { return m_imagePathA; }
    void setImagePathA(const std::string& path) { m_imagePathA = path; }

    const std::string& getImagePathB() const { return m_imagePathB; }
    void setImagePathB(const std::string& path) { m_imagePathB = path; }

    const std::string& getOutputImagePath() const { return m_outputImagePath; }
    void setOutputImagePath(const std::string& path) { m_outputImagePath = path; }

    const std::string& getAspectRatio() const { return m_aspectRatio; }
    void setAspectRatio(const std::string& ar) { m_aspectRatio = ar; }

    const std::string& getResolution() const { return m_resolution; }
    void setResolution(const std::string& res) { m_resolution = res; }

    const std::string& getModel() const { return m_model; }
    void setModel(const std::string& model) { m_model = model; }

    bool isAutoDownload() const { return m_autoDownload; }
    void setAutoDownload(bool val) { m_autoDownload = val; markDirty(); }

    bool isBatchApiMode() const { return m_batchApiMode; }
    void setBatchApiMode(bool val) { m_batchApiMode = val; markDirty(); }

    bool isGenerating() const { return m_isGenerating; }
    void setGenerating(bool val) { m_isGenerating = val; markDirty(); }

    const std::vector<std::string>& getTags() const { return m_tags; }
    void setTags(const std::vector<std::string>& tags) { m_tags = tags; }
    void addTag(const std::string& tag) { m_tags.push_back(tag); }

    const std::vector<std::string>& getHistoryOutputs() const { return m_historyOutputs; }
    void addHistoryOutput(const std::string& path) { m_historyOutputs.push_back(path); }

    const std::unordered_map<std::string, std::string>& getProperties() const { return m_properties; }
    void setProperty(const std::string& key, const std::string& val) { m_properties[key] = val; }
    std::string getProperty(const std::string& key, const std::string& defVal = "") const {
        auto it = m_properties.find(key);
        return it != m_properties.end() ? it->second : defVal;
    }

    int getHoveredHeaderButton() const { return m_hoveredHeaderButton; }
    void setHoveredHeaderButton(int btn) {
        if (m_hoveredHeaderButton != btn) {
            m_hoveredHeaderButton = btn;
            m_version++;
        }
    }

    bool isImageAreaHovered() const { return m_isImageAreaHovered; }
    void setImageAreaHovered(bool h) {
        if (m_isImageAreaHovered != h) {
            m_isImageAreaHovered = h;
            m_version++;
        }
    }

    int getHoveredImageActionBtn() const { return m_hoveredImageActionBtn; }
    void setHoveredImageActionBtn(int btn) {
        if (m_hoveredImageActionBtn != btn) {
            m_hoveredImageActionBtn = btn;
            m_version++;
        }
    }

    void markDirty() { m_version++; }
    uint32_t getVersion() const { return m_version; }

    // Refresh layout of input/output sockets along the sides of the node
    void updatePortLayout();

    static std::string getNodeKindName(NodeKind kind);
    static DirectX::XMFLOAT4 getDefaultHeaderColor(NodeKind kind);

protected:
    NodeKind m_kind{NodeKind::Custom};
    std::string m_subtitle;
    DirectX::XMFLOAT4 m_headerColor{0.15f, 0.45f, 0.85f, 1.0f};
    float m_headerHeight{36.0f};
    bool m_isCollapsed{false};
    bool m_isPinned{false};
    bool m_isResizeGripHovered{false};
    bool m_isTextEditing{false};
    int m_hoveredHeaderButton{-1};
    bool m_isImageAreaHovered{false};
    int m_hoveredImageActionBtn{-1};
    float m_expandedHeight{200.0f};

    std::vector<NodePort> m_inputPorts;
    std::vector<NodePort> m_outputPorts;

    std::string m_contentText;
    std::string m_imagePathA;
    std::string m_imagePathB;
    std::string m_outputImagePath;
    std::string m_aspectRatio{"1:1"};
    std::string m_resolution{"1024x1024"};
    std::string m_model{"gemini-2.5-flash-image"};
    bool m_autoDownload{false};
    bool m_batchApiMode{false};
    bool m_isGenerating{false};
    std::vector<std::string> m_tags;
    std::vector<std::string> m_historyOutputs;

    std::unordered_map<std::string, std::string> m_properties;
    uint32_t m_version{0};
};

} // namespace Canvas
