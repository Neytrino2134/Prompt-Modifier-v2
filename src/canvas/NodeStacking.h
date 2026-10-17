#pragma once
#include "NodeEntity.h"
namespace Canvas {
inline bool stackBelow(const CanvasEntity& a,const CanvasEntity& b) {
    const auto* first=dynamic_cast<const NodeEntity*>(&a);
    const auto* second=dynamic_cast<const NodeEntity*>(&b);
    const bool pinnedA=first&&first->isPinned(),pinnedB=second&&second->isPinned();
    if(pinnedA!=pinnedB)return !pinnedA;
    if(a.getZOrder()!=b.getZOrder())return a.getZOrder()<b.getZOrder();
    return a.getId()<b.getId();
}
}
