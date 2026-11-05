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
    // Docked and detached nodes get extra host buttons (NodeEntity::headerHostControls()).
    int hostControls;
    // Bit 0x100 of `hostButtons` means the copy / paste group is collapsed behind the tools toggle.
    explicit NodeHeaderLayout(float w,int hostButtons=0):width(w),hostControls(hostButtons&0xFF),toolsHidden((hostButtons&0x100)!=0) {}
    bool toolsHidden=false;
    // Tools toggle (Hide tools / More tools) sits at the end of the copy / paste group.
    static constexpr int toolsToggleId=13;
    // Help, rename, clear, copy, paste, duplicate: everything left of the host group.
    static bool inToolsGroup(int id) { return id==9||id==8||id==7||id==5||id==6||id==4||id==3; }
    int toggleIndex() const { return toolsHidden?0:7; }
    float toggleX() const { return width-10.f-size()-3*actionPitch()-12-windowGroupWidth(); }
    float size() const { return float(NodeVisualGeometry::buttonSize); }
    float actionPitch() const { return size()+4; }
    // The host group sits between the actions and Sever Connections, shifting the actions left.
    float windowGroupWidth() const { return hostControls?hostControls*actionPitch()+6:0.f; }
    bool singleRow() const { return width>=(toolsHidden?6:14)*actionPitch()+212+windowGroupWidth(); }
    float topPitch() const { return std::min(actionPitch(),std::max(size(),(width-20-size())/5)); }
    float secondRowY() const { return 10+size()+8; }
    float rowPitch() const { return size()+6; }
    int columns() const { return std::clamp(int((width-20+4)/actionPitch()),1,10); }
    // Narrowing a header with host buttons wraps in two steps: first the actions (copy, paste...)
    // move to a second row while the host group stays on top beside Sever Connections, then the
    // host group takes the second row and pushes the actions down to the third.
    bool hostOnTop() const { return hostControls && !singleRow() && width>=6*actionPitch()+180+windowGroupWidth(); }
    float hostRowY() const { return secondRowY(); }
    float actionsRowY() const { return secondRowY()+(hostControls&&!hostOnTop()?rowPitch():0.f); }
    float height() const {
        if(singleRow())return size()+22;
        return actionsRowY()+std::ceil(float(toggleIndex()+1)/columns())*rowPitch()+8;
    }
    // Visual order of the dock panel buttons: move left, left half, maximize, full screen focus, right half, move right.
    static constexpr std::array<int,6> dockOrder{0,2,4,5,3,1}; // 5 = Full Screen Focus
    QRectF button(int id) const {
        if(NodePresentation::simple())return {};
        if(id==toolsToggleId) {
            if(singleRow())return {toggleX(),10,size(),size()};
            const int cols=columns();
            return {10.+(toggleIndex()%cols)*actionPitch(),actionsRowY()+(toggleIndex()/cols)*rowPitch(),size(),size()};
        }
        if(toolsHidden&&inToolsGroup(id))return {};
        if(id>=10) {
            const int col=id==10?0:id==12?1:2;
            return {10.+col*topPitch(),10,size(),size()};
        }
        const auto pos=std::find(actions.begin(),actions.end(),id)-actions.begin();
        if(singleRow()) {
            const int gaps=(pos>=3)+(pos>=7)+(pos>=9);
            return {width-10.-size()-(9-pos)*actionPitch()-(3-gaps)*6-(pos<7?windowGroupWidth()+actionPitch():0.f),10,size(),size()};
        }
        if(id<=2)return {width-10.-size()-id*topPitch(),10,size(),size()};
        const int cols=columns();
        return {10.+(pos%cols)*actionPitch(),actionsRowY()+(pos/cols)*rowPitch(),size(),size()};
    }
    // Host controls, just left of Sever Connections. In a mini-app window: 0 size cycle, 1 previous
    // and 2 next screen half. In a dock panel: 0/1 move left/right, 2/3 left/right half, 4 maximize.
    static constexpr int windowButtonId=15;
    QRectF windowButton(int index) const {
        if(NodePresentation::simple() || index>=hostControls)return {};
        if(!singleRow() && !hostOnTop())return {10.+index*actionPitch(),hostRowY(),size(),size()};
        const float anchor=float(button(2).left())-(singleRow()?6:8);
        return {anchor-(hostControls-index)*actionPitch(),10,size(),size()};
    }
    QRectF title() const {
        const float x=float(button(11).right())+20;
        const float right=float(singleRow()?button(toolsHidden?toolsToggleId:9).left():hostOnTop()?windowButton(0).left():button(2).left())-8;
        return {x,10,std::max(0.f,right-x),size()};
    }
    int hitWindowButton(float x,float y) const {
        for(int index=0;index<hostControls;++index)if(windowButton(index).contains(x,y))return windowButtonId+index;
        return -1;
    }
    static constexpr float hiddenHeight=20.f;
    static QRectF restoreButton(float width=520.f) { return NodeHeaderLayout(width).button(12); }
    int hit(float x,float y) const {
        for(int id=0;id<=toolsToggleId;++id)if(button(id).contains(x,y))return id;
        return -1;
    }
    bool hasStatusPills() const {return !NodePresentation::simple() && singleRow() && width>=1040;}
    QRectF statusPill(int index) const {
        const float x=float(button(toolsHidden?toolsToggleId:9).left())-12-158;
        const float y=10+(size()-22)/2;
        if(index==1)return {x,y,98,22};
        if(index==0)return {x+106,y,22,22};
        return {x+136,y,22,22};
    }
};
}
