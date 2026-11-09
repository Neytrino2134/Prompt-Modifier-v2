#include "CanvasScene.h"
#include "NodeStacking.h"
#include <algorithm>

namespace Canvas {

namespace { constexpr float kMarkLayer = 1.0e6f; }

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
    // Rectangle marks always stack above nodes and nodeless elements, for hits as well as for drawing.
    entity->setZOrder(entity->getType() == EntityType::Rectangle ? kMarkLayer + m_topZOrder : m_topZOrder);

    m_entities[id] = entity;
    m_spatialIndex.insert(entity.get());
    if (entity->getType() == EntityType::Rectangle)
        m_rectangles.insert(id);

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
        m_rectangles.erase(id);
        releaseRectanglesOf(id);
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
            m_rectangles.erase(id);
            releaseRectanglesOf(id);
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
    addConnection(conn);
    return conn;
}

void CanvasScene::addConnection(std::shared_ptr<ConnectionEntity> connection) {
    if (!connection) return;
    auto next=m_nextConnectionId.load();
    while(next<=connection->getId() && !m_nextConnectionId.compare_exchange_weak(next,connection->getId()+1)) {}
    m_connections[connection->getId()] = connection;
    refreshConnectionPorts(connection);
    notifyChanged();
}

void CanvasScene::removeConnection(ConnectionId id) {
    auto it = m_connections.find(id);
    if (it != m_connections.end()) {
        const auto connection=it->second;
        m_connections.erase(it);
        refreshConnectionPorts(connection);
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
        removeConnection(cid);
    }
}

void CanvasScene::refreshConnectionPorts(const std::shared_ptr<ConnectionEntity>& connection) {
    for(auto id:{connection->getFromNodeId(),connection->getToNodeId()}) {
        auto node=std::dynamic_pointer_cast<NodeEntity>(getEntity(id));
        if(!node) continue;
        const auto& portId=id==connection->getFromNodeId()?connection->getFromPortId():connection->getToPortId();
        auto* port=node->findPort(portId); if(!port) continue;
        port->isConnected=false;
        for(const auto& [cid,c]:m_connections) if((c->getFromNodeId()==id && c->getFromPortId()==portId) ||
            (c->getToNodeId()==id && c->getToPortId()==portId)) {port->isConnected=true;break;}
        node->markDirty();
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
    m_arrows.clear();
    m_nextArrowId = 1;
    m_selectedIds.clear();
    m_rectangles.clear();
    m_groups.clear();
    m_nextGroupId = 1;
    m_topZOrder = 1.0f;
    notifyChanged();
}

bool CanvasScene::isLockedMember(EntityId id) const {
    if (m_lockedMembers.empty())
        return false;
    if (m_lockedMembers.contains(id))
        return true;
    if (!m_rectangles.contains(id))
        return false;
    const auto it = m_entities.find(id);
    return it != m_entities.end() &&
           m_lockedMembers.contains(static_cast<const RectangleEntity*>(it->second.get())->attachedId);
}

void CanvasScene::setGroups(std::vector<NodeGroup> groups) {
    for (const auto& group : groups)
        m_nextGroupId = std::max(m_nextGroupId, group.id + 1);
    m_groups = std::move(groups);
    m_collapsedMembers.clear();
    m_lockedMembers.clear();
    for (const auto& group : m_groups) {
        if (group.collapsed)
            m_collapsedMembers.insert(group.members.begin(), group.members.end());
        if (group.locked)
            m_lockedMembers.insert(group.members.begin(), group.members.end());
    }
    for (auto it = m_selectedIds.begin(); it != m_selectedIds.end();) { // hidden or locked entities cannot stay selected
        if (m_collapsedMembers.contains(*it) || isLockedMember(*it)) {
            if (auto entity = getEntity(*it))
                entity->setSelected(false);
            it = m_selectedIds.erase(it);
        } else {
            ++it;
        }
    }
    notifyChanged();
}

const NodeGroup* CanvasScene::groupOf(EntityId id) const {
    for (const auto& group : m_groups)
        if (std::find(group.members.begin(), group.members.end(), id) != group.members.end())
            return &group;
    return nullptr;
}

std::optional<Rect> CanvasScene::groupFrame(const NodeGroup& group, const std::unordered_set<EntityId>* exclude) const {
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    bool any = false;
    for (EntityId id : group.members) {
        if (exclude && exclude->contains(id))
            continue;
        const auto entity = getEntity(id);
        const auto* node = dynamic_cast<const NodeEntity*>(entity.get());
        if (!entity || (node && node->isHosted())) // docked nodes live off-canvas
            continue;
        const auto& b = entity->getBounds();
        minX = std::min(minX, b.left());
        minY = std::min(minY, b.top());
        maxX = std::max(maxX, b.right());
        maxY = std::max(maxY, b.bottom());
        any = true;
    }
    if (!any)
        return std::nullopt;
    using namespace NodeGroupLayout;
    const float height = group.collapsed ? collapsedHeight() : maxY - minY + topPadding + padding;
    return Rect{minX - padding, minY - topPadding, maxX - minX + padding * 2.f, height};
}

void CanvasScene::updateEntityBounds(EntityId id, const Rect& newBounds) {
    auto it = m_entities.find(id);
    if (it != m_entities.end()) {
        it->second->setBounds(newBounds);
        m_spatialIndex.update(it->second.get());
        notifyChanged();
    }
}

// Attached marks follow their object. Called once per frame, so a drag that moves a mark together with its
// object (both changed) is not applied twice: only a mark that stayed put is carried along.
void CanvasScene::syncRectangles() {
    static const auto same = [](const Rect& a, const Rect& b) {
        return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
    };
    for (EntityId markId : m_rectangles) {
        const auto found = m_entities.find(markId);
        if (found == m_entities.end())
            continue;
        auto* mark = static_cast<RectangleEntity*>(found->second.get());
        Rect sb = mark->getBounds();
        if (mark->attachedId && !getEntity(mark->attachedId))
            mark->attachedId = 0;
        if (mark->anchored && !same(sb, mark->lastSelf)) {
            // The mark itself was moved or resized: it sticks to the image its centre is over, or becomes free.
            EntityId target = 0;
            float topZ = -1e30f;
            for (CanvasEntity* candidate : m_spatialIndex.queryPointAll(sb.x + sb.width * .5f, sb.y + sb.height * .5f))
                if (candidate->getType() == EntityType::Image && !isCollapsedMember(candidate->getId()) &&
                    candidate->getZOrder() >= topZ) {
                    target = candidate->getId();
                    topZ = candidate->getZOrder();
                }
            mark->attachedId = target;
            mark->anchored = false;
        }
        const auto parent = mark->attachedId ? getEntity(mark->attachedId) : nullptr;
        const Rect pb = parent ? parent->getBounds() : Rect{0, 0, 1, 1};
        if (!mark->anchored) {
            mark->lastParent = pb;
            mark->lastSelf = sb;
            mark->anchored = true;
            continue;
        }
        if (parent && !same(pb, mark->lastParent) && same(sb, mark->lastSelf)) {
            const Rect& lp = mark->lastParent;
            const float sx = lp.width > 0.f ? pb.width / lp.width : 1.f, sy = lp.height > 0.f ? pb.height / lp.height : 1.f;
            sb = {pb.x + (sb.x - lp.x) * sx, pb.y + (sb.y - lp.y) * sy, sb.width * sx, sb.height * sy};
            mark->setBounds(sb);
            m_spatialIndex.update(mark);
            notifyChanged();
        }
        mark->lastParent = pb;
        mark->lastSelf = sb;
    }
}

// A deleted object frees the marks stuck to it; they stay where they are.
void CanvasScene::releaseRectanglesOf(EntityId parentId) {
    for (EntityId markId : m_rectangles)
        if (auto it = m_entities.find(markId); it != m_entities.end())
            if (auto* mark = static_cast<RectangleEntity*>(it->second.get()); mark->attachedId == parentId)
                mark->attachedId = 0;
}

void CanvasScene::bringToFront(EntityId id) {
    auto it = m_entities.find(id);
    if (it != m_entities.end()) {
        m_topZOrder += 1.0f;
        it->second->setZOrder(it->second->getType() == EntityType::Rectangle ? kMarkLayer + m_topZOrder : m_topZOrder);
        notifyChanged();
    }
}

std::vector<std::shared_ptr<CanvasEntity>> CanvasScene::queryVisible(const Rect& visibleWorldBounds) const {
    std::vector<CanvasEntity*> rawResults = m_spatialIndex.queryRange(visibleWorldBounds);
    std::vector<std::shared_ptr<CanvasEntity>> results;
    results.reserve(rawResults.size());

    for (CanvasEntity* raw : rawResults) {
        if (isCollapsedMember(raw->getId()))
            continue;
        auto it = m_entities.find(raw->getId());
        if (it != m_entities.end()) {
            results.push_back(it->second);
        }
    }

    // Sort by Z-order ascending for proper back-to-front rendering
    std::sort(results.begin(), results.end(), [](const auto& a, const auto& b) {
        return stackBelow(*a,*b);
    });

    return results;
}

std::shared_ptr<CanvasEntity> CanvasScene::hitTest(float worldX, float worldY) const {
    CanvasEntity* raw = m_spatialIndex.queryPoint(worldX, worldY);
    if (raw && !isCollapsedMember(raw->getId()) && !isLockedMember(raw->getId())) {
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
        if (isCollapsedMember(raw->getId()) || isLockedMember(raw->getId()))
            continue;
        auto it = m_entities.find(raw->getId());
        if (it != m_entities.end()) {
            results.push_back(it->second);
        }
    }
    return results;
}

void CanvasScene::select(EntityId id, bool clearOthers) {
    bool changed=false;
    if(isLockedMember(id))return;
    if(clearOthers)clearArrowSelection();
    if(clearOthers)for(auto it=m_selectedIds.begin();it!=m_selectedIds.end();) {
        if(*it==id) {++it;continue;}
        if(auto entity=getEntity(*it))entity->setSelected(false);
        it=m_selectedIds.erase(it);changed=true;
    }
    if(auto entity=getEntity(id);entity && m_selectedIds.insert(id).second) {entity->setSelected(true);changed=true;}
    if(changed)notifyChanged();
}

void CanvasScene::deselect(EntityId id) {
    if(!m_selectedIds.erase(id))return;
    if(auto entity=getEntity(id))entity->setSelected(false);
    notifyChanged();
}

void CanvasScene::toggleSelect(EntityId id) {
    auto it = m_entities.find(id);
    if (it != m_entities.end() && !isLockedMember(id)) {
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
    auto next=additive?m_selectedIds:std::unordered_set<EntityId>{};
    const auto candidates=queryInRect(rect);
    next.reserve(next.size()+candidates.size());
    for(const auto& entity:candidates)next.insert(entity->getId());
    if(next==m_selectedIds)return;
    for(auto id:m_selectedIds)if(!next.contains(id))if(auto entity=getEntity(id))entity->setSelected(false);
    for(auto id:next)if(!m_selectedIds.contains(id))if(auto entity=getEntity(id))entity->setSelected(true);
    m_selectedIds.swap(next);
    notifyChanged();
}

void CanvasScene::selectAll() {
    bool changed=false;
    for(auto& [id,entity]:m_entities)if(!isLockedMember(id)&&m_selectedIds.insert(id).second) {entity->setSelected(true);changed=true;}
    if(changed)notifyChanged();
}

void CanvasScene::addArrow(std::shared_ptr<CanvasArrow> arrow) {
    if (!arrow) return;
    m_nextArrowId = std::max(m_nextArrowId, arrow->id + 1);
    m_arrows[arrow->id] = std::move(arrow);
    notifyChanged();
}

void CanvasScene::removeArrow(ArrowId id) {
    if (m_arrows.erase(id)) notifyChanged();
}

std::shared_ptr<CanvasArrow> CanvasScene::getArrow(ArrowId id) const {
    const auto it = m_arrows.find(id);
    return it != m_arrows.end() ? it->second : nullptr;
}

std::vector<Point2D> CanvasScene::arrowPath(const CanvasArrow& arrow) const {
    auto boundsOf = [this](EntityId id, bool& ok) -> std::optional<Rect> {
        if (!id) return std::nullopt;
        const auto entity = getEntity(id);
        const auto* node = dynamic_cast<const NodeEntity*>(entity.get());
        if (!entity || isCollapsedMember(id) || (node && node->isHosted())) { ok = false; return std::nullopt; }
        return entity->getBounds();
    };
    bool ok = true;
    const auto a = boundsOf(arrow.fromId, ok), b = boundsOf(arrow.toId, ok);
    if (!ok) return {};
    return ArrowGeometry::path(ArrowGeometry::resolve(a, arrow.fromPoint, b, arrow.toPoint), arrow.style);
}

std::shared_ptr<CanvasArrow> CanvasScene::hitTestArrow(float worldX, float worldY, float tolerance) const {
    std::shared_ptr<CanvasArrow> best;
    float bestDistance = tolerance;
    for (const auto& [id, arrow] : m_arrows) {
        const auto pts = arrowPath(*arrow);
        if (pts.size() < 2) continue;
        const float d = ArrowGeometry::distanceToPath({worldX, worldY}, pts);
        if (d <= bestDistance) { bestDistance = d; best = arrow; }
    }
    return best;
}

std::vector<std::shared_ptr<CanvasArrow>> CanvasScene::getSelectedArrows() const {
    std::vector<std::shared_ptr<CanvasArrow>> result;
    for (const auto& [id, arrow] : m_arrows)
        if (arrow->selected && !arrowPath(*arrow).empty()) result.push_back(arrow);
    return result;
}

void CanvasScene::selectArrow(ArrowId id, bool clearOthers) {
    if (clearOthers) {
        clearSelection();
        clearArrowSelection();
    }
    if (auto arrow = getArrow(id)) arrow->selected = true;
    notifyChanged();
}

void CanvasScene::clearArrowSelection() {
    for (auto& [id, arrow] : m_arrows) arrow->selected = false;
}

void CanvasScene::clearSelection() {
    clearArrowSelection();
    if(m_selectedIds.empty())return;
    for(auto id:m_selectedIds)if(auto entity=getEntity(id))entity->setSelected(false);
    m_selectedIds.clear();notifyChanged();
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
        const auto* node = dynamic_cast<const NodeEntity*>(entity.get());
        const Rect b = node && node->isHosted() ? node->ghostBounds() : entity->getBounds();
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
