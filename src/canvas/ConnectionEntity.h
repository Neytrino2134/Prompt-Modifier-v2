#pragma once

#include "NodePort.h"
#include <string>
#include <cstdint>
#include <DirectXMath.h>

namespace Canvas {

using ConnectionId = uint64_t;
using EntityId = uint64_t;

class ConnectionEntity {
public:
    ConnectionEntity(
        ConnectionId id,
        EntityId fromNodeId,
        const std::string& fromPortId,
        EntityId toNodeId,
        const std::string& toPortId,
        PortDataType dataType = PortDataType::Text
    ) : m_id(id),
        m_fromNodeId(fromNodeId),
        m_fromPortId(fromPortId),
        m_toNodeId(toNodeId),
        m_toPortId(toPortId),
        m_dataType(dataType) {
        m_color = NodePort::getPortColor(dataType);
    }

    ConnectionId getId() const { return m_id; }
    EntityId getFromNodeId() const { return m_fromNodeId; }
    const std::string& getFromPortId() const { return m_fromPortId; }

    EntityId getToNodeId() const { return m_toNodeId; }
    const std::string& getToPortId() const { return m_toPortId; }

    PortDataType getDataType() const { return m_dataType; }
    void setDataType(PortDataType type) {
        m_dataType = type;
        m_color = NodePort::getPortColor(type);m_customColor=false;
    }

    DirectX::XMFLOAT4 getColor() const { return m_customColor?m_color:NodePort::getPortColor(m_dataType); }
    void setColor(const DirectX::XMFLOAT4& c) { m_color = c;m_customColor=true; }

    bool isSelected() const { return m_isSelected; }
    void setSelected(bool sel) { m_isSelected = sel; }

    bool isHovered() const { return m_isHovered; }
    // Hover colour: the Cutter tool lights a wire dark red, the Reroute tool light grey.
    void setHovered(bool hov) { m_isHovered = hov; m_hoverNeutral = false; }
    void setHoverNeutral(bool neutral) { m_hoverNeutral = neutral; }
    bool isHoverNeutral() const { return m_hoverNeutral; }

private:
    ConnectionId m_id{0};
    EntityId m_fromNodeId{0};
    std::string m_fromPortId;
    EntityId m_toNodeId{0};
    std::string m_toPortId;
    PortDataType m_dataType{PortDataType::Text};
    DirectX::XMFLOAT4 m_color{0.0f, 0.82f, 1.0f, 1.0f};
    bool m_customColor{false};
    bool m_isSelected{false};
    bool m_isHovered{false};
    bool m_hoverNeutral{false};
};

} // namespace Canvas
