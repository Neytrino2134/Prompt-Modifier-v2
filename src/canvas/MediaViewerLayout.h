#pragma once
#include "NodeEntity.h"
#include <QRectF>
namespace Canvas {
struct MediaViewerLayout {
    float width,height,top;explicit MediaViewerLayout(const NodeEntity& n):width(n.getBounds().width),height(n.getBounds().height),top(n.getHeaderHeight()+8+(n.getKind()==NodeKind::DataReader?36:0)){}
    QRectF preview()const{return {12,top+42,width-24,std::max(72.f,height-top-270)};}
    QRectF seek()const{return {64,preview().bottom()+8,width-128,24};}
    QRectF button(int id)const {
        if(id==0||id==1||id==12)return {width-112+(id==0?0:id==1?36:72),top,32,30};
        if(id==10||id==11)return {12+(id-10)*(width-140)/2,top,(width-148)/2,30};
        if(id==13)return {width-134,seek().bottom()+8,80,34};
        if(id>=2&&id<=9)return {12.0+(id-2)*38.0,seek().bottom()+8,34,34};
        return {};
    }
    QRectF volume()const{return {width-116,seek().bottom()+14,104,22};}
    QRectF information()const{return {12,seek().bottom()+48,width-24,44};}
    QRectF item(int row)const{return {12,information().bottom()+8+row*28,width-24,26};}
    int hit(QPointF point)const {if(seek().contains(point))return 20;if(volume().contains(point))return 21;for(int i=0;i<13;++i)if(button(i).contains(point))return i;for(int i=0;i<3;++i)if(item(i).contains(point))return 100+i;if(preview().contains(point))return 2;return -1;}
};
}
