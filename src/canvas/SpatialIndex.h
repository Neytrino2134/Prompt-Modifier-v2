#pragma once

#include "CanvasEntity.h"
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <memory>
#include <cmath>

namespace Canvas {

class SpatialIndex {
public:
    explicit SpatialIndex(float cellSize = 500.0f);

    void insert(CanvasEntity* entity);
    void remove(CanvasEntity* entity);
    void update(CanvasEntity* entity);
    void clear();

    // Queries
    std::vector<CanvasEntity*> queryRange(const Rect& range) const;
    CanvasEntity* queryPoint(float worldX, float worldY) const;
    std::vector<CanvasEntity*> queryPointAll(float worldX, float worldY) const;

    size_t getCellCount() const { return m_grid.size(); }

private:
    struct CellKey {
        int cx = 0;
        int cy = 0;

        bool operator==(const CellKey& o) const {
            return cx == o.cx && cy == o.cy;
        }
    };

    struct CellKeyHash {
        size_t operator()(const CellKey& k) const noexcept {
            // Standard boost-like 2D hash combine
            size_t h1 = std::hash<int>{}(k.cx);
            size_t h2 = std::hash<int>{}(k.cy);
            return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
        }
    };

    void getCellRange(const Rect& r, int& minCx, int& minCy, int& maxCx, int& maxCy) const;

    float m_cellSize{500.0f};
    std::unordered_map<CellKey, std::vector<CanvasEntity*>, CellKeyHash> m_grid;
    std::unordered_map<EntityId, Rect> m_entityBoundsCache;
};

} // namespace Canvas
