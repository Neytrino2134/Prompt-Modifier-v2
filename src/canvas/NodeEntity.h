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
    PromptProcessor,
    ImageOutput,
    CharacterCard,
    ImageAnalyzer,
    Translator,
    GeminiChat,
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

    // Port management
    void addInputPort(const std::string& portId, const std::string& name, PortDataType type);
    void addOutputPort(const std::string& portId, const std::string& name, PortDataType type);

    const std::vector<NodePort>& getInputPorts() const { return m_inputPorts; }
    const std::vector<NodePort>& getOutputPorts() const { return m_outputPorts; }

    NodePort* findPort(const std::string& portId);
    const NodePort* findPort(const std::string& portId) const;

    Point2D getPortWorldPosition(const std::string& portId) const;
    const NodePort* hitTestPort(float worldX, float worldY, float hitRadius = 12.0f) const;

    // Node content state & data storage (text, prompts, parameters)
    const std::string& getContentText() const { return m_contentText; }
    void setContentText(const std::string& text) { m_contentText = text; }

    const std::unordered_map<std::string, std::string>& getProperties() const { return m_properties; }
    void setProperty(const std::string& key, const std::string& val) { m_properties[key] = val; }
    std::string getProperty(const std::string& key, const std::string& defVal = "") const {
        auto it = m_properties.find(key);
        return it != m_properties.end() ? it->second : defVal;
    }

    // Refresh layout of input/output sockets along the sides of the node
    void updatePortLayout();

    static std::string getNodeKindName(NodeKind kind);
    static DirectX::XMFLOAT4 getDefaultHeaderColor(NodeKind kind);

protected:
    NodeKind m_kind{NodeKind::Custom};
    std::string m_subtitle;
    DirectX::XMFLOAT4 m_headerColor{0.15f, 0.45f, 0.85f, 1.0f};
    float m_headerHeight{34.0f};
    bool m_isCollapsed{false};
    float m_expandedHeight{200.0f};

    std::vector<NodePort> m_inputPorts;
    std::vector<NodePort> m_outputPorts;

    std::string m_contentText;
    std::unordered_map<std::string, std::string> m_properties;
};

} // namespace Canvas
