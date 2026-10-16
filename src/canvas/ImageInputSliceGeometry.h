#pragma once
#include "NodeEntity.h"
#include <QSize>
#include <QRect>
#include <cmath>

namespace Canvas {
inline QRect imageSlicePixels(const QRectF& bounds,const QSize& source) {
    if(!source.isValid())return {};
    const int left=std::clamp(int(std::floor(bounds.left()*source.width())),0,source.width()-1);
    const int top=std::clamp(int(std::floor(bounds.top()*source.height())),0,source.height()-1);
    const int right=std::clamp(int(std::floor(bounds.right()*source.width())),left+1,source.width());
    const int bottom=std::clamp(int(std::floor(bounds.bottom()*source.height())),top+1,source.height());
    return {left,top,right-left,bottom-top};
}
inline QRect gridSlicePixels(const NodeEntity& node,const QRectF& bounds,const QSize& source) {
    auto rect=imageSlicePixels(bounds,source);
    if(!node.isBorderThicknessEnabled())return rect;
    bool ok=false;
    const int raw=QString::fromStdString(node.getImageInputSetting("grid_border_width","2")).toInt(&ok);
    const int gutter=ok?std::clamp(raw,0,200):2;
    const bool all=node.getImageInputSetting("grid_border_mode","inner")=="all";
    const int left=(all || bounds.left()>node.getCropX()+1e-6)?gutter/2:0;
    const int top=(all || bounds.top()>node.getCropY()+1e-6)?gutter/2:0;
    const int right=(all || bounds.right()<node.getCropX()+node.getCropW()-1e-6)?(gutter+1)/2:0;
    const int bottom=(all || bounds.bottom()<node.getCropY()+node.getCropH()-1e-6)?(gutter+1)/2:0;
    return rect.adjusted(left,top,-right,-bottom);
}
}
