#include "CanvasEntity.h"

namespace Canvas {

CanvasEntity::CanvasEntity(EntityId id, EntityType type, const Rect& bounds)
    : m_id(id), m_type(type), m_bounds(bounds) {
}

} // namespace Canvas
