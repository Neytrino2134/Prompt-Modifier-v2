#pragma once
#include <QRectF>
#include "NodeVisualGeometry.h"
#include "NodePresentation.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace Canvas {
// Shared world-space geometry for painting, pointer input and tooltip anchors.
struct NodeHeaderLayout {
    static constexpr std::array<int,10> actions{9,8,7,5,6,4,3,2,1,0};
    float width;
    explicit NodeHeaderLayout(float w):width(w) {}
    float size() const { return float(NodeVisualGeometry::buttonSize); }
    float actionPitch() const { return size()+4; }
    bool singleRow() const { return width>=13*actionPitch()+212; }
    float topPitch() const { return std::min(actionPitch(),std::max(size(),(width-20-size())/5)); }
    float secondRowY() const { return 10+size()+8; }
    float rowPitch() const { return size()+6; }
    int columns() const { return std::clamp(int((width-20+4)/actionPitch()),1,10); }
    float height() const { return singleRow()?size()+22:secondRowY()+std::ceil(7.f/columns())*rowPitch()+8; }
    QRectF button(int id) const {
        if(NodePresentation::simple())return {};
        if(id>=10) {
            const int col=id==10?0:id==12?1:2;
            return {10.+col*topPitch(),10,size(),size()};
        }
        const auto pos=std::find(actions.begin(),actions.end(),id)-actions.begin();
        if(singleRow()) {
            const int gaps=(pos>=3)+(pos>=7)+(pos>=9);
            return {width-10.-size()-(9-pos)*actionPitch()-(3-gaps)*6,10,size(),size()};
        }
        if(id<=2)return {width-10.-size()-id*topPitch(),10,size(),size()};
        const int cols=columns();
        return {10.+(pos%cols)*actionPitch(),secondRowY()+(pos/cols)*rowPitch(),size(),size()};
    }
    QRectF title() const {
        const float x=float(button(11).right())+20;
        const float right=float(button(singleRow()?9:2).left())-8;
        return {x,10,std::max(0.f,right-x),size()};
    }
    static constexpr float hiddenHeight=20.f;
    static QRectF restoreButton(float width=520.f) { return NodeHeaderLayout(width).button(12); }
    int hit(float x,float y) const {
        for(int id=0;id<13;++id)if(button(id).contains(x,y))return id;
        return -1;
    }
    bool hasStatusPills() const {return !NodePresentation::simple() && singleRow() && width>=1040;}
    QRectF statusPill(int index) const {
        const float x=float(button(9).left())-12-357;
        const float y=10+(size()-22)/2;
        if(index==0)return {x,y,155,22};
        if(index==1)return {x+163,y,90,22};
        return {x+261,y,96,22};
    }
};
}
