#pragma once

#include "CanvasEntity.h"
#include "ImageEntity.h"
#include "NodeEntity.h"
#include "ConnectionEntity.h"
#include "SpatialIndex.h"
#include <vector>
#include <memory>
#include <unordered_map>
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

    // Entity updates
    void updateEntityBounds(EntityId id, const Rect& newBounds);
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
    void refreshConnectionPorts(const std::shared_ptr<ConnectionEntity>& connection);

    std::atomic<EntityId> m_nextId{1};
    std::atomic<ConnectionId> m_nextConnectionId{1};
    std::unordered_map<EntityId, std::shared_ptr<CanvasEntity>> m_entities;
    std::unordered_map<ConnectionId, std::shared_ptr<ConnectionEntity>> m_connections;
    std::unordered_set<EntityId> m_selectedIds;
    SpatialIndex m_spatialIndex;
    float m_topZOrder{1.0f};
    ChangeCallback m_onSceneChanged;
    std::shared_ptr<int> m_lifetime{std::make_shared<int>(0)};
};

} // namespace Canvas
