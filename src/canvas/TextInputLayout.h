#pragma once
#include "NodeEntity.h"
namespace Canvas {
struct TextInputLayout {
    float x=20,y,width,height;
    explicit TextInputLayout(const NodeEntity& node):y(node.getHeaderHeight()+12),width(node.getBounds().width-40),height(node.getBounds().height){}
    QRectF library() const {return {x,y,width-286,42};}
    QRectF libraryWindow() const {return {x+width-278,y,40,42};}
    QRectF detach() const {return {x+width-230,y,40,42};} // put the text on the canvas as a node-less frame
    QRectF action(int index) const {return {x+width+(index==0?-184:-136+index*48),y,40,42};}
    QRectF clearText() const {return {x+width-136,y,40,42};}
    QRectF field() const {return {x,y+54,width,std::max(40.f,height-y-90)};}
    int hit(QPointF point) const {if(detach().contains(point))return 6;if(clearText().contains(point))return 5;if(library().contains(point))return 0;if(libraryWindow().contains(point))return 4;for(int i=0;i<3;++i)if(action(i).contains(point))return i+1;return -1;}
};
}
