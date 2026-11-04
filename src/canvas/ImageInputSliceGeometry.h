#pragma once
#include "NodeEntity.h"
#include <QSize>
#include <QRect>
#include <cmath>
#include <QImage>
#include <QPainter>
#include <QPolygonF>
#include <vector>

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
// N-gon crop: `crop` is the bounding-box slice (`pixels` inside the source). Pixels outside the polygon are
// filled with the nearest edge pixel inside it (along the row, then from the nearest filled row).
inline void fillOutsidePolygon(QImage& crop,const std::vector<QPointF>& polygon,const QRect& pixels,const QSize& source) {
    if(polygon.size()<3||crop.isNull())return;
    crop=crop.convertToFormat(QImage::Format_ARGB32);
    QPolygonF local;
    for(const auto& pt:polygon)local<<QPointF(pt.x()*source.width()-pixels.x(),pt.y()*source.height()-pixels.y());
    QImage mask(crop.size(),QImage::Format_Grayscale8);
    mask.fill(0);
    {
        QPainter p(&mask);
        p.setRenderHint(QPainter::Antialiasing,false);
        p.setPen(QPen(Qt::white,1.5));
        p.setBrush(Qt::white);
        p.drawPolygon(local);
    }
    const int w=crop.width(),h=crop.height();
    std::vector<bool> rowHasInside(h,false);
    for(int y=0;y<h;++y) {
        const uchar* m=mask.constScanLine(y);
        auto* line=reinterpret_cast<QRgb*>(crop.scanLine(y));
        std::vector<int> left(w,-1),right(w,-1);
        int last=-1;
        for(int x=0;x<w;++x){if(m[x])last=x;left[x]=last;}
        last=-1;
        for(int x=w-1;x>=0;--x){if(m[x])last=x;right[x]=last;}
        for(int x=0;x<w;++x) {
            if(m[x]){rowHasInside[y]=true;continue;}
            const int l=left[x],r=right[x];
            if(l<0&&r<0)continue;
            line[x]=line[l<0?r:r<0?l:(x-l<=r-x?l:r)]; // inside pixels are never overwritten
        }
    }
    for(int y=0;y<h;++y) {
        if(rowHasInside[y])continue;
        int best=-1;
        for(int d=1;d<h&&best<0;++d){
            if(y-d>=0&&rowHasInside[y-d])best=y-d;
            else if(y+d<h&&rowHasInside[y+d])best=y+d;
        }
        if(best>=0)std::copy_n(crop.constScanLine(best),size_t(crop.bytesPerLine()),crop.scanLine(y));
    }
}
}
