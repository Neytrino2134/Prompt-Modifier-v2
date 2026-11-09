#pragma once

#include "CanvasEntity.h"
#include "ImageEntity.h"
#include "RectangleEntity.h"
#include "NodeEntity.h"
#include "ConnectionEntity.h"
#include "CanvasArrow.h"
#include "NodeGroup.h"
#include "SpatialIndex.h"
#include <vector>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <atomic>

namespace Canvas {

class CanvasScene {
public:
    CanvasScene();
    ~CanvasScene();
    std::weak_ptr<int> lifetime() const { return m_lifetime; }

    // Entity lifecycle
    EntityId generateId();
    void addEntity(std::shared_ptr<CanvasEntity> entity);
    void removeEntity(EntityId id);
    void removeEntities(const std::vector<EntityId>& ids);
    std::shared_ptr<CanvasEntity> getEntity(EntityId id) const;
    void clear();

    // Entity updates. Attached rectangle marks follow the object they stick to.
    void updateEntityBounds(EntityId id, const Rect& newBounds);
    const std::unordered_set<EntityId>& rectangles() const { return m_rectangles; }
    void syncRectangles();
    void bringToFront(EntityId id);

    // Connections
    ConnectionId generateConnectionId();
    bool canConnect(EntityId fromNodeId, const std::string& fromPortId, EntityId toNodeId, const std::string& toPortId) const;
    std::shared_ptr<ConnectionEntity> addConnection(EntityId fromNodeId, const std::string& fromPortId, EntityId toNodeId, const std::string& toPortId, PortDataType type = PortDataType::Text);
    void addConnection(std::shared_ptr<ConnectionEntity> connection);
    void removeConnection(ConnectionId id);
    void removeConnectionsForNode(EntityId nodeId);
    std::shared_ptr<ConnectionEntity> getConnection(ConnectionId id) const;
    const std::unordered_map<ConnectionId, std::shared_ptr<ConnectionEntity>>& getAllConnections() const { return m_connections; }
    std::vector<std::shared_ptr<ConnectionEntity>> getConnectionsForNode(EntityId nodeId) const;

    // Mind-map arrows: drawing only, never part of the data graph.
    ArrowId generateArrowId() { return m_nextArrowId++; }
    void addArrow(std::shared_ptr<CanvasArrow> arrow);
    void removeArrow(ArrowId id);
    std::shared_ptr<CanvasArrow> getArrow(ArrowId id) const;
    const std::unordered_map<ArrowId, std::shared_ptr<CanvasArrow>>& getAllArrows() const { return m_arrows; }
    // Current polyline of an arrow; empty when an attached object is gone, hidden or docked.
    std::vector<Point2D> arrowPath(const CanvasArrow& arrow) const;
    std::shared_ptr<CanvasArrow> hitTestArrow(float worldX, float worldY, float tolerance) const;
    std::vector<std::shared_ptr<CanvasArrow>> getSelectedArrows() const;
    void selectArrow(ArrowId id, bool clearOthers = true);
    void clearArrowSelection();

    // Queries
    std::vector<std::shared_ptr<CanvasEntity>> queryVisible(const Rect& visibleWorldBounds) const;
    std::shared_ptr<CanvasEntity> hitTest(float worldX, float worldY) const;
    std::vector<std::shared_ptr<CanvasEntity>> queryInRect(const Rect& rect) const;

    // Selection
    void select(EntityId id, bool clearOthers = true);
    void deselect(EntityId id);
    void toggleSelect(EntityId id);
    void selectInRect(const Rect& rect, bool additive = false);
    void selectAll();
    void clearSelection();
    std::vector<std::shared_ptr<CanvasEntity>> getSelectedEntities() const;
    size_t getSelectedCount() const { return m_selectedIds.size(); }
    bool isSelected(EntityId id) const { return m_selectedIds.find(id) != m_selectedIds.end(); }

    // Groups, back to front
    const std::vector<NodeGroup>& groups() const { return m_groups; }
    void setGroups(std::vector<NodeGroup> groups);
    uint64_t generateGroupId() { return m_nextGroupId++; }
    const NodeGroup* groupOf(EntityId id) const;
    // Members of collapsed groups are hidden: not drawn, hit, selected or wired.
    bool isCollapsedMember(EntityId id) const { return m_collapsedMembers.contains(id); }
    bool hasCollapsedMembers() const { return !m_collapsedMembers.empty(); }
    // Members of a locked group cannot be hit, selected, moved or resized; neither can a rectangle mark
    // attached to such a member.
    bool isLockedMember(EntityId id) const;
    // Frame around the live, on-canvas members (minus `exclude`); none when no member is left.
    std::optional<Rect> groupFrame(const NodeGroup& group, const std::unordered_set<EntityId>* exclude = nullptr) const;

    // Aggregate statistics & bounds
    size_t getTotalEntityCount() const { return m_entities.size(); }
    Rect computeTotalBounds() const;

    // Direct iteration
    const std::unordered_map<EntityId, std::shared_ptr<CanvasEntity>>& getAllEntities() const {
        return m_entities;
    }

    // Callbacks for UI/Renderer notification
    using ChangeCallback = std::function<void()>;
    void setOnSceneChanged(ChangeCallback cb) { m_onSceneChanged = cb; }

private:
    void notifyChanged();
    void releaseRectanglesOf(EntityId parentId);
    void refreshConnectionPorts(const std::shared_ptr<ConnectionEntity>& connection);

    std::atomic<EntityId> m_nextId{1};
    std::atomic<ConnectionId> m_nextConnectionId{1};
    std::unordered_map<EntityId, std::shared_ptr<CanvasEntity>> m_entities;
    std::unordered_map<ConnectionId, std::shared_ptr<ConnectionEntity>> m_connections;
    std::unordered_set<EntityId> m_selectedIds;
    std::unordered_map<ArrowId, std::shared_ptr<CanvasArrow>> m_arrows;
    ArrowId m_nextArrowId{1};
    std::vector<NodeGroup> m_groups;
    std::unordered_set<EntityId> m_collapsedMembers;
    std::unordered_set<EntityId> m_lockedMembers;
    std::unordered_set<EntityId> m_rectangles;
    uint64_t m_nextGroupId{1};
    SpatialIndex m_spatialIndex;
    float m_topZOrder{1.0f};
    ChangeCallback m_onSceneChanged;
    std::shared_ptr<int> m_lifetime{std::make_shared<int>(0)};
};

} // namespace Canvas
