#pragma once
#include <QRect>
#include <QVector>
#include <algorithm>
namespace QuickCanvas {
// All coordinates are global logical pixels, including negative monitor origins.
struct CapturePanelGeometry {QRect actions,drawing;};
inline CapturePanelGeometry capturePanelGeometry(const QRect& selection,const QRect& available,QSize actions,QSize drawing) {
    constexpr int gap=12,inset=8;
    auto fit=[&](QPoint point,QSize size){return QRect(QPoint(std::clamp(point.x(),available.left(),available.right()+1-size.width()),std::clamp(point.y(),available.top(),available.bottom()+1-size.height())),size);};
    actions=actions.boundedTo(available.size());drawing=drawing.boundedTo(available.size());
    int bottom=selection.bottom()+1+gap;
    if(bottom+actions.height()>available.bottom()+1)bottom=selection.bottom()+1-inset-actions.height();
    const QRect action=fit(QPoint(selection.right()+1-actions.width(),bottom),actions);
    const int y=std::clamp(selection.top(),available.top(),available.bottom()+1-drawing.height());
    const QVector<int> xs{selection.right()+1+gap,selection.right()+1-inset-drawing.width(),selection.left()-gap-drawing.width(),selection.left()+inset,available.left()};
    for(int x:xs)for(int top:{y,action.top()-gap-drawing.height(),action.bottom()+1+gap}) {
        const QRect candidate(QPoint(x,top),drawing);
        if(available.contains(candidate) && !candidate.intersects(action.adjusted(-4,-4,4,4)))return {action,candidate};
    }
    return {action,fit(QPoint(available.left(),available.top()),drawing)};
}
inline QVector<QRect> captureFreeRooms(QRect bounds,const QVector<QRect>& obstacles) {
    QVector<QRect> rooms{bounds};
    for(const auto& block:obstacles) {
        if(block.isEmpty())continue;
        const auto excluded=block.adjusted(-8,-8,8,8);QVector<QRect> next;
        for(const auto& room:rooms) {
            const auto hit=room.intersected(excluded);
            if(hit.isEmpty()){next.append(room);continue;}
            // Overlapping free strips are intentional: preserve large usable rectangles.
            for(const QRect part:{QRect(room.left(),room.top(),room.width(),hit.top()-room.top()),
                QRect(room.left(),hit.bottom()+1,room.width(),room.bottom()-hit.bottom()),
                QRect(room.left(),room.top(),hit.left()-room.left(),room.height()),
                QRect(hit.right()+1,room.top(),room.right()-hit.right(),room.height())})if(!part.isEmpty())next.append(part);
        }
        rooms=next;
    }
    return rooms;
}
inline QRect captureHubGeometry(const QRect& selection,const QRect& available,QSize desired,const QRect& toolbar={},const QRect& drawing={}) {
    constexpr int gap=12,inset=8;
    desired=desired.boundedTo(available.size());const QVector<QRect> obstacles{toolbar,drawing};
    auto clear=[&](QRect candidate){for(const auto& block:obstacles)if(!block.isEmpty() && candidate.intersects(block.adjusted(-4,-4,4,4)))return false;return available.contains(candidate);};
    const int y=std::clamp(selection.top(),available.top(),available.bottom()+1-desired.height());
    for(bool right:{true,false}) {
        int x=right?selection.right()+1+gap:selection.left()-gap-desired.width();
        for(int pass=0;pass<3;++pass) {
            const QRect candidate(QPoint(x,y),desired);if(clear(candidate))return candidate;
            for(const auto& block:obstacles)if(!block.isEmpty() && candidate.intersects(block.adjusted(-4,-4,4,4)))
                x=right?std::max(x,block.right()+1+gap):std::min(x,block.left()-gap-desired.width());
        }
    }
    auto chooseRoom=[&](QRect bounds) {
        QRect best;int bestArea=0;
        for(const auto& room:captureFreeRooms(bounds,obstacles)) {
            if(room.width()<320 || room.height()<300)continue;
            const QSize size=desired.boundedTo(room.size());const int area=size.width()*size.height();
            const QRect candidate(QPoint(room.right()+1-size.width(),std::clamp(selection.top()+inset,room.top(),room.bottom()+1-size.height())),size);
            if(area>bestArea || (area==bestArea && candidate.left()>best.left())){best=candidate;bestArea=area;}
        }
        return best;
    };
    const auto inside=chooseRoom(selection.intersected(available).adjusted(inset,inset,-inset,-inset));if(!inside.isEmpty())return inside;
    // Small selections cannot contain the HUB: use free space on the same monitor.
    const auto outside=chooseRoom(available);if(!outside.isEmpty())return outside;
    return QRect(QPoint(available.left(),available.top()),desired);
}
}
