#pragma once
#include <QRect>
#include <algorithm>
namespace QuickCanvas {
// All coordinates are global logical pixels, including negative monitor origins.
inline QRect captureHubGeometry(const QRect& selection,const QRect& available,QSize desired,const QRect& toolbar={}) {
    constexpr int gap=12,inset=8;
    desired=desired.boundedTo(available.size());
    const int y=std::clamp(selection.top(),available.top(),available.bottom()+1-desired.height());
    const QRect right(QPoint(selection.right()+1+gap,y),desired);
    if(available.contains(right))return right;
    const QRect left(QPoint(selection.left()-gap-desired.width(),y),desired);
    if(available.contains(left))return left;
    const QRect inside=selection.intersected(available).adjusted(inset,inset,-inset,-inset);
    if(inside.width()>=320 && inside.height()>=300) {
        auto room=inside;
        const QRect initial(QPoint(room.right()+1-std::min(desired.width(),room.width()),room.top()),desired.boundedTo(room.size()));
        if(initial.intersects(toolbar)) {
            auto below=room;below.setTop(std::max(room.top(),toolbar.bottom()+gap));
            auto above=room;above.setBottom(std::min(room.bottom(),toolbar.top()-gap));
            if(below.height()>=300)room=below;
            else if(above.height()>=300)room=above;
        }
        desired=desired.boundedTo(room.size());
        return QRect(QPoint(room.right()+1-desired.width(),room.top()),desired);
    }
    // Tiny selections on narrow displays cannot contain a usable HUB.
    return QRect(QPoint(std::clamp(selection.right()+1-desired.width(),available.left(),available.right()+1-desired.width()),y),desired);
}
}
