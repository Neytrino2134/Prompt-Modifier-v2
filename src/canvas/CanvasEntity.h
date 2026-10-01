#pragma once

#include "CanvasCamera.h"
#include <string>
#include <vector>
#include <memory>
#include <cstdint>

namespace Canvas {

enum class EntityType {
    Image,
    PromptNode,
    ModifierNode,
    GroupNode,
    OutputNode,
    Custom
};

enum class PortDirection {
    Input,
    Output
};

struct NodePort {
    std::string id;
    std::string name;
    std::string dataType; // e.g. "image", "prompt", "modifier", "style"
    PortDirection direction;
    Point2D localPosition; // relative to entity bounds top-left
};

using EntityId = uint64_t;

class CanvasEntity {
public:
    CanvasEntity(EntityId id, EntityType type, const Rect& bounds);
    virtual ~CanvasEntity() = default;

    EntityId getId() const { return m_id; }
    EntityType getType() const { return m_type; }

    const Rect& getBounds() const { return m_bounds; }
    void setBounds(const Rect& bounds) { m_bounds = bounds; }
    void setPosition(float x, float y) { m_bounds.x = x; m_bounds.y = y; }
    void setSize(float w, float h) { m_bounds.width = w; m_bounds.height = h; }

    float getZOrder() const { return m_zOrder; }
    void setZOrder(float z) { m_zOrder = z; }

    bool isSelected() const { return m_isSelected; }
    void setSelected(bool selected) { m_isSelected = selected; }

    bool isHovered() const { return m_isHovered; }
    void setHovered(bool hovered) { m_isHovered = hovered; }

    // Hit testing
    virtual bool hitTest(float worldX, float worldY) const {
        return m_bounds.contains(worldX, worldY);
    }

    virtual bool intersects(const Rect& rect) const {
        return m_bounds.intersects(rect);
    }

    // Future node support: ports & connections
    const std::vector<NodePort>& getPorts() const { return m_ports; }
    void addPort(const NodePort& port) { m_ports.push_back(port); }

    // Custom metadata / title
    const std::string& getTitle() const { return m_title; }
    void setTitle(const std::string& title) { m_title = title; }

protected:
    EntityId m_id{0};
    EntityType m_type{EntityType::Image};
    Rect m_bounds{0.0f, 0.0f, 100.0f, 100.0f};
    float m_zOrder{0.0f};
    bool m_isSelected{false};
    bool m_isHovered{false};
    std::string m_title;
    std::vector<NodePort> m_ports;
};

} // namespace Canvas
