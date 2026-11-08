#include "NodeEntity.h"
#include "ImageOutputLayout.h"
#include "ImageEditorLayout.h"
#include "TextInputLayout.h"
#include "NodeLayout.h"
#include <algorithm>
#include <cmath>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QVariant>

namespace Canvas {

void NodeEntity::addInputPort(const std::string &portId, const std::string &name, PortDataType type) {
    if (auto *existing = findPort(portId)) {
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

void NodeEntity::addOutputPort(const std::string &portId, const std::string &name, PortDataType type) {
    if (auto *existing = findPort(portId)) {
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
    syncVisualOutputType();
    updatePortLayout();
}

NodePort *NodeEntity::findPort(const std::string &portId) {
    for (auto &p : m_inputPorts) {
        if (p.id == portId)
            return &p;
    }
    for (auto &p : m_outputPorts) {
        if (p.id == portId)
            return &p;
    }
    return nullptr;
}

const NodePort *NodeEntity::findPort(const std::string &portId) const {
    for (const auto &p : m_inputPorts) {
        if (p.id == portId)
            return &p;
    }
    for (const auto &p : m_outputPorts) {
        if (p.id == portId)
            return &p;
    }
    return nullptr;
}

void NodeEntity::updatePortLayout() {
    const float headerHeight=getHeaderHeight();
    const float inset=m_kind==NodeKind::RerouteDot?0.f:NodeVisualGeometry::frameInset;
    const float left=inset, right=m_bounds.width-inset;
    if (m_kind == NodeKind::RerouteDot) {
        // Minimal dot socket centered
        if (!m_inputPorts.empty()) {
            m_inputPorts[0].localPos = DirectX::XMFLOAT2(left, m_bounds.height * 0.5f);
        }
        if (!m_outputPorts.empty()) {
            m_outputPorts[0].localPos = DirectX::XMFLOAT2(right, m_bounds.height * 0.5f);
        }
        return;
    }

    if (m_isCollapsed) {
        for (size_t i = 0; i < m_inputPorts.size(); ++i) {
            m_inputPorts[i].localPos = DirectX::XMFLOAT2(left, m_bounds.height * 0.5f);
        }
        for (size_t i = 0; i < m_outputPorts.size(); ++i) {
            m_outputPorts[i].localPos = DirectX::XMFLOAT2(right, m_bounds.height * 0.5f);
        }
        return;
    }

    if(m_kind==NodeKind::ImageViewer) {
        size_t index=0;
        for(const bool image:{true,false})for(auto& port:m_outputPorts)
            if((port.dataType==PortDataType::Image || port.dataType==PortDataType::Svg)==image)
                port.localPos={right,m_bounds.height*float(++index)/float(m_outputPorts.size()+1)};
        return;
    }
    if(m_kind==NodeKind::ImageOutput) {
        const ImageOutputLayout layout(*this);
        const float imageY=float(layout.imageRect().center().y()),textY=float(layout.promptRect().center().y());
        for(auto& p:m_inputPorts)p.localPos={left,(p.dataType==PortDataType::Image||p.dataType==PortDataType::Svg)?imageY:textY};
        for(auto& p:m_outputPorts)p.localPos={right,(p.dataType==PortDataType::Image||p.dataType==PortDataType::Svg)?imageY:textY};
        return;
    }
    if(m_kind==NodeKind::Note) {
        const float center=headerHeight+(m_bounds.height-headerHeight)*.5f;
        for(auto& port:m_inputPorts)port.localPos={left,center};
        for(auto& port:m_outputPorts)port.localPos={right,center+((port.dataType==PortDataType::Image||port.dataType==PortDataType::Svg)?-18.f:18.f)};
        return;
    }
    if(m_kind==NodeKind::TextInput) {
        const float textY=float(TextInputLayout(*this).field().center().y());
        for(auto& p:m_inputPorts)p.localPos={left,textY};
        for(auto& p:m_outputPorts)p.localPos={right,textY};
        return;
    }
    if(m_kind==NodeKind::DataReader && !NodePresentation::evenlySpacedPorts) {
        const float center=headerHeight+(m_bounds.height-headerHeight)*.5f;
        for(auto& p:m_inputPorts)p.localPos={left,center};
        const float step=28.f;
        for(size_t i=0;i<m_outputPorts.size();++i)
            m_outputPorts[i].localPos={right,center+(float(i)-float(m_outputPorts.size()-1)*.5f)*step};
        return;
    }

    if (m_kind == NodeKind::ImageEditor) {
        // AI Image Editor specific socket positions matching React layout
        const float inImageY = headerHeight + 12.0f + 110.0f;
        const float inImageBY = headerHeight + 12.0f + 175.0f;
        const float inPromptY = std::clamp(m_bounds.height * 0.72f, headerHeight + 260.0f, m_bounds.height - 45.0f);

        for (size_t i = 0; i < m_inputPorts.size(); ++i) {
            auto &p = m_inputPorts[i];
            if (p.id == "in_image_a" || p.id == "in_image") {
                p.localPos = DirectX::XMFLOAT2(left, inImageY);
            } else if (p.id == "in_image_b") {
                p.localPos = DirectX::XMFLOAT2(left, inImageBY);
            } else if (p.id == "in_prompt") {
                p.localPos = DirectX::XMFLOAT2(left, inPromptY);
            } else {
                float step = (inPromptY - inImageY) / static_cast<float>(std::max(size_t(1), m_inputPorts.size() - 1));
                p.localPos = DirectX::XMFLOAT2(left, inImageY + i * step);
            }
        }

        const float centerY = m_bounds.height * 0.5f;
        if (m_outputPorts.size() == 1) {
            m_outputPorts[0].localPos = DirectX::XMFLOAT2(right, centerY);
        } else if (m_outputPorts.size() > 1) {
            float startY = centerY - 18.0f * (m_outputPorts.size() - 1) * 0.5f;
            for (size_t i = 0; i < m_outputPorts.size(); ++i) {
                m_outputPorts[i].localPos = DirectX::XMFLOAT2(right, startY + i * 22.0f);
            }
        }
        return;
    }

    if(NodePresentation::evenlySpacedPorts) {
        auto distribute=[&](auto& ports,float x) {
            for(size_t i=0;i<ports.size();++i)
                ports[i].localPos={x,headerHeight+(m_bounds.height-headerHeight)*float(i+1)/float(ports.size()+1)};
        };
        distribute(m_inputPorts,left);
        distribute(m_outputPorts,right);
        return;
    }

    // Input ports aligned on the left edge
    if (m_inputPorts.size() == 1) {
        m_inputPorts[0].localPos =
            DirectX::XMFLOAT2(left, headerHeight + (m_bounds.height - headerHeight) * 0.5f);
    } else if (m_inputPorts.size() > 1) {
        float availableH = m_bounds.height - headerHeight - 24.0f;
        float step = availableH / static_cast<float>(m_inputPorts.size() - 1);
        for (size_t i = 0; i < m_inputPorts.size(); ++i) {
            float py = headerHeight + 12.0f + i * step;
            m_inputPorts[i].localPos = DirectX::XMFLOAT2(left, py);
        }
    }

    // Output ports aligned on the right edge
    if (m_outputPorts.size() == 1) {
        m_outputPorts[0].localPos =
            DirectX::XMFLOAT2(right, headerHeight + (m_bounds.height - headerHeight) * 0.5f);
    } else if (m_outputPorts.size() > 1) {
        float availableH = m_bounds.height - headerHeight - 24.0f;
        float step = availableH / static_cast<float>(m_outputPorts.size() - 1);
        for (size_t i = 0; i < m_outputPorts.size(); ++i) {
            float py = headerHeight + 12.0f + i * step;
            m_outputPorts[i].localPos = DirectX::XMFLOAT2(right, py);
        }
    }
}

Rect NodeEntity::ghostBounds() const {
    const size_t rows = std::max(m_inputPorts.size(), m_outputPorts.size());
    return {m_restoreBounds.x, m_restoreBounds.y, NodeHosting::ghostWidth,
            std::max(NodeHosting::ghostMinHeight, 20.f + NodeHosting::ghostPortPitch * float(rows))};
}

bool NodeEntity::isPortHidden(const NodePort &port) const {
    if (m_kind == NodeKind::PromptProcessor)
        return (port.id == "in_image" || port.id == "out_image") &&
               getProperty("prompt_processor_tab", "standard") != "multiview";
    if (m_kind != NodeKind::ImageEditor)
        return false;
    const bool bankB = getProperty("editor_source_bank", "A") == "B";
    if (port.id == "in_image_a" || port.id == "in_image")
        return bankB;
    if (port.id == "in_image_b")
        return !bankB;
    if (port.id == "out_image")
        return isSequenceMode();
    if (port.id == "out_sequence")
        return !isSequenceMode();
    if (port.id == "out_history")
        return m_isCollapsed || ImageEditorLayout(*this).historyViewport().isEmpty();
    return false;
}

Point2D NodeEntity::getPortWorldPosition(const std::string &portId) const {
    const NodePort *port = findPort(portId);
    if (!port) {
        return Point2D{m_bounds.x, m_bounds.y};
    }
    // Wires of a docked or detached node attach to its ghost card on the canvas.
    if (isHosted()) {
        const auto ghost = ghostBounds();
        const auto &ports = port->direction == PortDirection::Input ? m_inputPorts : m_outputPorts;
        const auto index = std::find_if(ports.begin(), ports.end(), [&](const auto &p) { return &p == port; }) - ports.begin();
        return {port->direction == PortDirection::Input ? ghost.x : ghost.right(),
                ghost.y + ghost.height * float(index + 1) / float(ports.size() + 1)};
    }
    if (m_kind == NodeKind::ImageEditor && !m_isCollapsed && port->id != "in_prompt") {
        // Ports sit opposite their windows: input window, output window, history window below it.
        const ImageEditorLayout layout(*this);
        float y = port->localPos.y;
        if (port->id == "in_image_a" || port->id == "in_image" || port->id == "in_image_b")
            y = float(layout.inputViewport().center().y());
        else if (port->id == "out_image" || port->id == "out_sequence")
            y = float(layout.outputViewport().center().y());
        else if (port->id == "out_history" && !layout.historyViewport().isEmpty())
            y = float(layout.historyViewport().center().y());
        const float x = NodePresentation::simple() ? (port->direction == PortDirection::Input ? NodeVisualGeometry::frameInset : m_bounds.width - NodeVisualGeometry::frameInset)
                                                   : port->localPos.x;
        return {m_bounds.x + x, m_bounds.y + y};
    }
    if (m_kind == NodeKind::PromptProcessor && !m_isCollapsed && !NodePresentation::simple() &&
        !NodePresentation::evenlySpacedPorts) {
        // Multiview tab: image ports beside the picture, text ports beside the prompts.
        const bool image = port->dataType == PortDataType::Image;
        const bool multiview = getProperty("prompt_processor_tab", "standard") == "multiview";
        float y = m_bounds.height * (multiview ? (image ? .28f : .75f) : .5f);
        if (!image) {
            const auto &ports = port->direction == PortDirection::Input ? m_inputPorts : m_outputPorts;
            int index = 0, count = 0;
            for (const auto &candidate : ports)
                if (candidate.dataType != PortDataType::Image) {
                    if (&candidate == port)
                        index = count;
                    ++count;
                }
            y += (float(index) - float(count - 1) * .5f) * 28.f;
        }
        const float x = port->direction == PortDirection::Input ? NodeVisualGeometry::frameInset
                                                                 : m_bounds.width - NodeVisualGeometry::frameInset;
        return {m_bounds.x + x, m_bounds.y + y};
    }
    if(NodePresentation::simple() && !m_isCollapsed && m_kind!=NodeKind::RerouteDot) {
        const auto fields=NodeLayout::getTextFields(*this);
        const auto& ports=port->direction==PortDirection::Input?m_inputPorts:m_outputPorts;
        if(NodePresentation::evenlySpacedPorts && fields.empty() && m_kind!=NodeKind::Note && m_kind!=NodeKind::ImageOutput && m_kind!=NodeKind::TextInput && m_kind!=NodeKind::ImageEditor)
            return {m_bounds.x+port->localPos.x,m_bounds.y+port->localPos.y};
        int index=0,count=0;
        for(const auto& candidate:ports)if(candidate.dataType==port->dataType) {
            if(&candidate==port)index=count;
            ++count;
        }
        float y=(getHeaderHeight()+m_bounds.height)*.5f;
        if(port->dataType==PortDataType::Text || port->dataType==PortDataType::Prompt || port->dataType==PortDataType::Modifier) {
            if(!fields.empty())y=float(fields[std::min(size_t(index),fields.size()-1)].bounds.center().y());
        } else if((port->dataType==PortDataType::Image || port->dataType==PortDataType::Svg) && !fields.empty())
            y=(getHeaderHeight()+8+float(fields.front().bounds.top())-6)*.5f;
        if(fields.size()<=1 || port->dataType==PortDataType::Image || port->dataType==PortDataType::Svg)y+=(index-(count-1)*.5f)*18.f;
        y=std::clamp(y,getHeaderHeight()+8,m_bounds.height-8);
        return {m_bounds.x+(port->direction==PortDirection::Input?NodeVisualGeometry::frameInset:m_bounds.width-NodeVisualGeometry::frameInset),m_bounds.y+y};
    }
    return Point2D{m_bounds.x + port->localPos.x, m_bounds.y + port->localPos.y};
}

const NodePort *NodeEntity::hitTestPort(float worldX, float worldY, float hitRadius) const {
    for (const auto &p : m_inputPorts) {
        if (isPortHidden(p)) continue;
        const auto position=getPortWorldPosition(p.id);
        float dx = worldX - position.x;
        float dy = worldY - position.y;
        if (std::sqrt(dx * dx + dy * dy) <= (p.radius + hitRadius)) {
            return &p;
        }
    }

    for (const auto &p : m_outputPorts) {
        if (isPortHidden(p)) continue;
        const auto position=getPortWorldPosition(p.id);
        float dx = worldX - position.x;
        float dy = worldY - position.y;
        if (std::sqrt(dx * dx + dy * dy) <= (p.radius + hitRadius)) {
            return &p;
        }
    }

    return nullptr;
}

} // namespace Canvas





