#include "SpatialIndex.h"
#include <algorithm>

namespace Canvas {

SpatialIndex::SpatialIndex(float cellSize)
    : m_cellSize(cellSize > 10.0f ? cellSize : 500.0f) {
}

void SpatialIndex::getCellRange(const Rect& r, int& minCx, int& minCy, int& maxCx, int& maxCy) const {
    minCx = static_cast<int>(std::floor(r.left() / m_cellSize));
    minCy = static_cast<int>(std::floor(r.top() / m_cellSize));
    maxCx = static_cast<int>(std::floor(r.right() / m_cellSize));
    maxCy = static_cast<int>(std::floor(r.bottom() / m_cellSize));
}

void SpatialIndex::insert(CanvasEntity* entity) {
    if (!entity) return;

    Rect r = entity->getBounds().normalized();
    m_entityBoundsCache[entity->getId()] = r;

    int minCx, minCy, maxCx, maxCy;
    getCellRange(r, minCx, minCy, maxCx, maxCy);

    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            m_grid[{cx, cy}].push_back(entity);
        }
    }
}

void SpatialIndex::remove(CanvasEntity* entity) {
    if (!entity) return;

    auto it = m_entityBoundsCache.find(entity->getId());
    if (it == m_entityBoundsCache.end()) return;

    Rect r = it->second;
    m_entityBoundsCache.erase(it);

    int minCx, minCy, maxCx, maxCy;
    getCellRange(r, minCx, minCy, maxCx, maxCy);

    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            auto gridIt = m_grid.find({cx, cy});
            if (gridIt != m_grid.end()) {
                auto& vec = gridIt->second;
                vec.erase(std::remove(vec.begin(), vec.end(), entity), vec.end());
                if (vec.empty()) {
                    m_grid.erase(gridIt);
                }
            }
        }
    }
}

void SpatialIndex::update(CanvasEntity* entity) {
    if (!entity) return;
    const auto cached = m_entityBoundsCache.find(entity->getId());
    if (cached != m_entityBoundsCache.end()) {
        int oldL, oldT, oldR, oldB, newL, newT, newR, newB;
        const Rect bounds = entity->getBounds().normalized();
        getCellRange(cached->second,oldL,oldT,oldR,oldB);
        getCellRange(bounds,newL,newT,newR,newB);
        if (oldL==newL && oldT==newT && oldR==newR && oldB==newB) {
            // Most drag steps stay in the same cells. Queries read live geometry;
            // retain memberships and update the cache used by later removal.
            cached->second = bounds;
            return;
        }
    }
    remove(entity);
    insert(entity);
}

void SpatialIndex::clear() {
    m_grid.clear();
    m_entityBoundsCache.clear();
}

std::vector<CanvasEntity*> SpatialIndex::queryRange(const Rect& range) const {
    std::vector<CanvasEntity*> results;
    Rect normRange = range.normalized();

    int minCx, minCy, maxCx, maxCy;
    getCellRange(normRange, minCx, minCy, maxCx, maxCy);

    std::unordered_set<EntityId> visited;

    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            auto it = m_grid.find({cx, cy});
            if (it != m_grid.end()) {
                for (CanvasEntity* entity : it->second) {
                    if (visited.insert(entity->getId()).second) {
                        if (entity->intersects(normRange)) {
                            results.push_back(entity);
                        }
                    }
                }
            }
        }
    }

    return results;
}

CanvasEntity* SpatialIndex::queryPoint(float worldX, float worldY) const {
    int cx = static_cast<int>(std::floor(worldX / m_cellSize));
    int cy = static_cast<int>(std::floor(worldY / m_cellSize));

    auto it = m_grid.find({cx, cy});
    if (it == m_grid.end()) return nullptr;

    CanvasEntity* topEntity = nullptr;
    float maxZ = -1e9f;

    for (CanvasEntity* entity : it->second) {
        if (entity->hitTest(worldX, worldY)) {
            if (entity->getZOrder() > maxZ) {
                maxZ = entity->getZOrder();
                topEntity = entity;
            }
        }
    }

    return topEntity;
}

std::vector<CanvasEntity*> SpatialIndex::queryPointAll(float worldX, float worldY) const {
    std::vector<CanvasEntity*> results;
    int cx = static_cast<int>(std::floor(worldX / m_cellSize));
    int cy = static_cast<int>(std::floor(worldY / m_cellSize));

    auto it = m_grid.find({cx, cy});
    if (it != m_grid.end()) {
        std::unordered_set<EntityId> visited;
        for (CanvasEntity* entity : it->second) {
            if (visited.insert(entity->getId()).second) {
                if (entity->hitTest(worldX, worldY)) {
                    results.push_back(entity);
                }
            }
        }
    }
    return results;
}

} // namespace Canvas
