#pragma once
#include "NodeEntity.h"
#include <QRectF>
#include "rendering/ToggleAnimationManager.h"
namespace Canvas {
struct ImageViewerLayout {
    QRectF image,details,heading,ocr,copy,toggle,field,parameters,vector;
    bool collapsed;
    explicit ImageViewerLayout(const NodeEntity& node){
        const auto b=node.getBounds();
        const float top=node.getHeaderHeight()+6.f;
        collapsed=node.getProperty("viewer_prompt_collapsed","1")=="1";
        const float progress=Rendering::ToggleAnimationManager::instance().progress(node.getId(),9100,!collapsed);
        const float detailHeight=28.f+progress*(std::min(170.f,std::max(100.f,(b.height-top-16.f)*.45f))-28.f);
        image={10,top,b.width-20,std::max(20.f,b.height-top-16.f-detailHeight)};
        details={10,image.bottom()+6,b.width-20,detailHeight};
        const bool svg=QString::fromStdString(node.getImagePathA()).endsWith(".svg",Qt::CaseInsensitive);
        heading={details.x()+8,details.y()+4,details.width()-102-(svg?26:0),20};
        ocr={details.right()-84,details.y()+4,22,20};
        copy={details.right()-58,details.y()+4,22,20};
        if(svg)vector={details.right()-110,details.y()+4,22,20}; // copy the drawing as vector data (Photoshop, Illustrator)
        toggle={details.right()-30,details.y()+4,22,20};
        parameters={details.x()+8,details.y()+28,details.width()-16,20};
        field={details.x()+6,details.y()+51,details.width()-12,std::max(24.,details.height()-57)};
    }
};
}
