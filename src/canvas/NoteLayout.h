#pragma once
#include "NodeEntity.h"
#include "GalleryPreviewSize.h"
#include "core/text/NoteNodeState.h"
#include <QRectF>
#include <algorithm>
namespace Canvas {
struct NoteLayout {
    float width,y,top,height,cardW,cardH;int columns,rows,offset,count;
    bool reference;
    // Hide Panel on a note removes the tabs, library and font row; the text field takes their place.
    bool hidden;
    explicit NoteLayout(const NodeEntity& node):NoteLayout(node,Core::Text::NoteNodeState::fromNode(node)){}
    NoteLayout(const NodeEntity& node,const Core::Text::NoteNodeState& state) {
        width=node.getBounds().width;y=node.getHeaderHeight()+6; height=node.getBounds().height;
        hidden=node.isHeaderHidden();
        count=int(state.references.size());reference=state.activeTab=="reference";top=hidden?y:y+72;
        const int previewSize=GalleryPreviewSize::get(node,false,184);
        columns=std::max(1,int((width-16)/previewSize));cardW=(width-24-8*(columns-1))/columns;
        cardH=std::clamp(height-top-12,120.f,std::max(120.f,previewSize*218.f/184));
        rows=std::max(1,int((height-top-10)/(cardH+8)));
        offset=std::clamp(std::atoi(node.getProperty("note_page","0").c_str()),0,maxOffset());
        offset=offset/columns*columns;
    }
    int capacity()const{return columns*rows;}
    int maxOffset()const{return std::max(0,((count+1+columns-1)/columns-rows)*columns);}
    // The tabs leave room for the "detach to canvas" square at the right end of the same row.
    QRectF tab(int i)const{const float room=width-24-36;return {12+(room+6)/2*i,y,(room-6)/2,30};}
    QRectF detach()const{return {width-42,y,30,30};}
    // Library menu and font controls share one row: the menu on the left, the controls (8 x 30) and size on the right.
    // Same 42 px row, 40 x 42 buttons on a 48 px pitch as the Text Input toolbar.
    float libraryWidth()const{return std::max(120.f,width-24-8-8*48-56);}
    float formatX()const{return 12+libraryWidth()+8;}
    QRectF library()const{return {12,y+36,libraryWidth(),42};}
    QRectF format(int i)const{return {formatX()+i*48.f,y+36,40,42};}
    QRectF sizeLabel()const{return {formatX()+8*48.f,y+36,48,42};}
    QRectF field()const{const float top=hidden?y:y+86;return {10,top,width-20,std::max(40.f,height-top-12)};}
    QRectF gallery()const{return {12,y+72,width-24,std::max(1.f,height-y-84)};}
    QRectF action(int id)const {if(id==15||id==16)return {width-212+(id-15)*32,y+36,28,28};if(id==11)return {width-42,y+36,30,28};if(id==12)return {width-78,y+36,30,28};if(id==13)return {width-148,y+36,28,28};return {width-114,y+36,28,28};}
    // Empty references: one big drop area instead of a lone add card.
    QRectF emptyZone()const{return {12,top,width-24,std::max(40.f,height-top-12)};}
    QRectF card(int i)const {int n=i-offset;return {12+(n%columns)*(cardW+8),top+(n/columns)*(cardH+8),cardW,cardH};}
    QRectF image(int i)const{return card(i).adjusted(5,30,-5,-54);}
    QRectF caption(int i)const {auto r=card(i);return {r.x()+5,r.bottom()-49,r.width()-10,44};}
    QRectF remove(int i)const {auto r=card(i);return {r.right()-27,r.y()+3,24,24};}
    QRectF copy(int i)const {auto r=card(i);return {r.right()-54,r.y()+3,24,24};}
    QRectF order(int i)const {auto r=card(i);return {r.x()+5,r.y()+4,40,22};}
    bool visible(int i)const{return i>=offset&&i<offset+capacity()&&i<=count;}
    int hit(QPointF p)const {
        if(hidden&&!reference)return -1;
        if(!hidden){if(tab(0).contains(p))return 0;if(tab(1).contains(p))return 1;if(detach().contains(p))return 17;}
        if(!reference){if(library().contains(p))return 2;for(int i=0;i<8;++i)if(format(i).contains(p))return 3+i;return -1;}
        if(!hidden)for(int id=11;id<=16;++id)if(action(id).contains(p))return id;
        if(count==0)return emptyZone().contains(p)?12:-1;
        for(int i=offset;i<=count&&i<offset+capacity();++i) {
            if(!card(i).contains(p))continue;if(i==count)return 12;
            if(remove(i).contains(p))return 1000+i*10+1;
            if(copy(i).contains(p))return 1000+i*10+2;
            if(order(i).contains(p))return 1000+i*10+3;
            if(caption(i).contains(p))return 1000+i*10+4;
            if(image(i).contains(p))return 1000+i*10;
        }return -1;
    }
};
}
