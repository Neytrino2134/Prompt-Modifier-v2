#pragma once
#include "NodeEntity.h"
#include <QRectF>
namespace Canvas {
struct ImageViewerLayout {
    QRectF image,details;
    explicit ImageViewerLayout(const NodeEntity& node){
        const auto b=node.getBounds();
        const float top=node.getHeaderHeight()+6.f;
        const float detailHeight=std::min(132.f,std::max(60.f,(b.height-top-16.f)*.45f));
        image={10,top,b.width-20,std::max(20.f,b.height-top-16.f-detailHeight)};
        details={10,image.bottom()+6,b.width-20,detailHeight};
    }
};
}
