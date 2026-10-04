#include "CanvasScene.h"
#include <algorithm>

namespace Canvas {

CanvasScene::CanvasScene() : m_spatialIndex(500.0f) {
}

CanvasScene::~CanvasScene() {
    clear();
}

EntityId CanvasScene::generateId() {
    return m_nextId.fetch_add(1);
}

void CanvasScene::addEntity(std::shared_ptr<CanvasEntity> entity) {
    if (!entity) return;

    EntityId id = entity->getId();
    auto next=m_nextId.load();
    while(next<=id && !m_nextId.compare_exchange_weak(next,id+1)) {}
    if (m_entities.find(id) != m_entities.end()) {
        m_spatialIndex.remove(m_entities[id].get());
    }

    m_topZOrder += 1.0f;
    entity->setZOrder(m_topZOrder);

    m_entities[id] = entity;
    m_spatialIndex.insert(entity.get());

    if (entity->isSelected()) {
        m_selectedIds.insert(id);
    }

    notifyChanged();
}

void CanvasScene::removeEntity(EntityId id) {
    removeConnectionsForNode(id);
    auto it = m_entities.find(id);
    if (it != m_entities.end()) {
        m_spatialIndex.remove(it->second.get());
        m_selectedIds.erase(id);
        m_entities.erase(it);
        notifyChanged();
    }
}

void CanvasScene::removeEntities(const std::vector<EntityId>& ids) {
    for (EntityId id : ids) {
        removeConnectionsForNode(id);
        auto it = m_entities.find(id);
        if (it != m_entities.end()) {
            m_spatialIndex.remove(it->second.get());
            m_selectedIds.erase(id);
            m_entities.erase(it);
        }
    }
    notifyChanged();
}

ConnectionId CanvasScene::generateConnectionId() {
    return m_nextConnectionId.fetch_add(1);
}

bool CanvasScene::canConnect(EntityId fromNodeId, const std::string& fromPortId, EntityId toNodeId, const std::string& toPortId) const {
    if (fromNodeId == toNodeId) return false;

    auto fromEntity = getEntity(fromNodeId);
    auto toEntity = getEntity(toNodeId);
    if (!fromEntity || !toEntity) return false;

    auto fromNode = std::dynamic_pointer_cast<NodeEntity>(fromEntity);
    auto toNode = std::dynamic_pointer_cast<NodeEntity>(toEntity);
    if (!fromNode || !toNode) return false;

    auto p1 = fromNode->findPort(fromPortId);
    auto p2 = toNode->findPort(toPortId);
    if (!p1 || !p2) return false;

    // Must connect Output to Input (or Input to Output)
    if (p1->direction == p2->direction) return false;

    // Strict type compatibility: Text only connects to Text, Image only to Image
    if (!NodePort::areDataTypesCompatible(p1->dataType, p2->dataType)) {
        return false;
    }

    return true;
}

std::shared_ptr<ConnectionEntity> CanvasScene::addConnection(
    EntityId fromNodeId,
    const std::string& fromPortId,
    EntityId toNodeId,
    const std::string& toPortId,
    PortDataType type
) {
    ConnectionId cid = generateConnectionId();
    auto conn = std::make_shared<ConnectionEntity>(cid, fromNodeId, fromPortId, toNodeId, toPortId, type);
    m_connections[cid] = conn;

    // Mark ports as connected
    auto fromEnt = std::dynamic_pointer_cast<NodeEntity>(getEntity(fromNodeId));
    if (fromEnt) {
        auto p = fromEnt->findPort(fromPortId);
        if (p) p->isConnected = true;
    }
    auto toEnt = std::dynamic_pointer_cast<NodeEntity>(getEntity(toNodeId));
    if (toEnt) {
        auto p = toEnt->findPort(toPortId);
        if (p) p->isConnected = true;
    }

    notifyChanged();
    return conn;
}

void CanvasScene::addConnection(std::shared_ptr<ConnectionEntity> connection) {
    if (!connection) return;
    auto next=m_nextConnectionId.load();
    while(next<=connection->getId() && !m_nextConnectionId.compare_exchange_weak(next,connection->getId()+1)) {}
    m_connections[connection->getId()] = connection;
    notifyChanged();
}

void CanvasScene::removeConnection(ConnectionId id) {
    auto it = m_connections.find(id);
    if (it != m_connections.end()) {
        m_connections.erase(it);
        notifyChanged();
    }
}

void CanvasScene::removeConnectionsForNode(EntityId nodeId) {
    std::vector<ConnectionId> toRemove;
    for (const auto& [cid, conn] : m_connections) {
        if (conn->getFromNodeId() == nodeId || conn->getToNodeId() == nodeId) {
            toRemove.push_back(cid);
        }
    }
    for (ConnectionId cid : toRemove) {
        m_connections.erase(cid);
    }
}

std::shared_ptr<ConnectionEntity> CanvasScene::getConnection(ConnectionId id) const {
    auto it = m_connections.find(id);
    return it != m_connections.end() ? it->second : nullptr;
}

std::vector<std::shared_ptr<ConnectionEntity>> CanvasScene::getConnectionsForNode(EntityId nodeId) const {
    std::vector<std::shared_ptr<ConnectionEntity>> result;
    for (const auto& [cid, conn] : m_connections) {
        if (conn->getFromNodeId() == nodeId || conn->getToNodeId() == nodeId) {
            result.push_back(conn);
        }
    }
    return result;
}

std::shared_ptr<CanvasEntity> CanvasScene::getEntity(EntityId id) const {
    auto it = m_entities.find(id);
    if (it != m_entities.end()) {
        return it->second;
    }
    return nullptr;
}

void CanvasScene::clear() {
    m_lifetime=std::make_shared<int>(0);
    m_spatialIndex.clear();
    m_entities.clear();
    m_connections.clear();
    m_selectedIds.clear();
    m_topZOrder = 1.0f;
    notifyChanged();
}

void CanvasScene::updateEntityBounds(EntityId id, const Rect& newBounds) {
    auto it = m_entities.find(id);
    if (it != m_entities.end()) {
        it->second->setBounds(newBounds);
        m_spatialIndex.update(it->second.get());
        notifyChanged();
    }
}

void CanvasScene::bringToFront(EntityId id) {
    auto it = m_entities.find(id);
    if (it != m_entities.end()) {
        m_topZOrder += 1.0f;
        it->second->setZOrder(m_topZOrder);
        notifyChanged();
    }
}

std::vector<std::shared_ptr<CanvasEntity>> CanvasScene::queryVisible(const Rect& visibleWorldBounds) const {
    std::vector<CanvasEntity*> rawResults = m_spatialIndex.queryRange(visibleWorldBounds);
    std::vector<std::shared_ptr<CanvasEntity>> results;
    results.reserve(rawResults.size());

    for (CanvasEntity* raw : rawResults) {
        auto it = m_entities.find(raw->getId());
        if (it != m_entities.end()) {
            results.push_back(it->second);
        }
    }

    // Sort by Z-order ascending for proper back-to-front rendering
    std::sort(results.begin(), results.end(), [](const auto& a, const auto& b) {
        return a->getZOrder() < b->getZOrder();
    });

    return results;
}

std::shared_ptr<CanvasEntity> CanvasScene::hitTest(float worldX, float worldY) const {
    CanvasEntity* raw = m_spatialIndex.queryPoint(worldX, worldY);
    if (raw) {
        auto it = m_entities.find(raw->getId());
        if (it != m_entities.end()) {
            return it->second;
        }
    }
    return nullptr;
}

std::vector<std::shared_ptr<CanvasEntity>> CanvasScene::queryInRect(const Rect& rect) const {
    std::vector<CanvasEntity*> rawResults = m_spatialIndex.queryRange(rect);
    std::vector<std::shared_ptr<CanvasEntity>> results;
    results.reserve(rawResults.size());

    for (CanvasEntity* raw : rawResults) {
        auto it = m_entities.find(raw->getId());
        if (it != m_entities.end()) {
            results.push_back(it->second);
        }
    }
    return results;
}

void CanvasScene::select(EntityId id, bool clearOthers) {
    if (clearOthers) {
        clearSelection();
    }

    auto it = m_entities.find(id);
    if (it != m_entities.end()) {
        it->second->setSelected(true);
        m_selectedIds.insert(id);
        notifyChanged();
    }
}

void CanvasScene::deselect(EntityId id) {
    auto it = m_entities.find(id);
    if (it != m_entities.end()) {
        it->second->setSelected(false);
        m_selectedIds.erase(id);
        notifyChanged();
    }
}

void CanvasScene::toggleSelect(EntityId id) {
    auto it = m_entities.find(id);
    if (it != m_entities.end()) {
        bool newState = !it->second->isSelected();
        it->second->setSelected(newState);
        if (newState) {
            m_selectedIds.insert(id);
        } else {
            m_selectedIds.erase(id);
        }
        notifyChanged();
    }
}

void CanvasScene::selectInRect(const Rect& rect, bool additive) {
    if (!additive) {
        clearSelection();
    }

    std::vector<std::shared_ptr<CanvasEntity>> inRect = queryInRect(rect);
    for (auto& entity : inRect) {
        entity->setSelected(true);
        m_selectedIds.insert(entity->getId());
    }
    notifyChanged();
}

void CanvasScene::selectAll() {
    for (auto& [id, entity] : m_entities) {
        entity->setSelected(true);
        m_selectedIds.insert(id);
    }
    notifyChanged();
}

void CanvasScene::clearSelection() {
    for (EntityId id : m_selectedIds) {
        auto it = m_entities.find(id);
        if (it != m_entities.end()) {
            it->second->setSelected(false);
        }
    }
    m_selectedIds.clear();
    notifyChanged();
}

std::vector<std::shared_ptr<CanvasEntity>> CanvasScene::getSelectedEntities() const {
    std::vector<std::shared_ptr<CanvasEntity>> results;
    results.reserve(m_selectedIds.size());
    for (EntityId id : m_selectedIds) {
        auto it = m_entities.find(id);
        if (it != m_entities.end()) {
            results.push_back(it->second);
        }
    }
    return results;
}

Rect CanvasScene::computeTotalBounds() const {
    if (m_entities.empty()) {
        return Rect{-500.0f, -500.0f, 1000.0f, 1000.0f};
    }

    float minX = 1e9f, minY = 1e9f;
    float maxX = -1e9f, maxY = -1e9f;

    for (const auto& [id, entity] : m_entities) {
        const Rect& b = entity->getBounds();
        minX = std::min(minX, b.left());
        minY = std::min(minY, b.top());
        maxX = std::max(maxX, b.right());
        maxY = std::max(maxY, b.bottom());
    }

    return Rect{minX, minY, maxX - minX, maxY - minY};
}

void CanvasScene::notifyChanged() {
    if (m_onSceneChanged) {
        m_onSceneChanged();
    }
}

} // namespace Canvas
