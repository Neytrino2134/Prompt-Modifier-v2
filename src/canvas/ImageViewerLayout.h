#pragma once
#include "NodeEntity.h"
#include <QRectF>
#include "rendering/ToggleAnimationManager.h"
namespace Canvas {
struct ImageViewerLayout {
    QRectF image,details,heading,copy,toggle,field,parameters;
    bool collapsed;
    explicit ImageViewerLayout(const NodeEntity& node){
        const auto b=node.getBounds();
        const float top=node.getHeaderHeight()+6.f;
        collapsed=node.getProperty("viewer_prompt_collapsed","1")=="1";
        const float progress=Rendering::ToggleAnimationManager::instance().progress(node.getId(),9100,!collapsed);
        const float detailHeight=28.f+progress*(std::min(170.f,std::max(100.f,(b.height-top-16.f)*.45f))-28.f);
        image={10,top,b.width-20,std::max(20.f,b.height-top-16.f-detailHeight)};
        details={10,image.bottom()+6,b.width-20,detailHeight};
        heading={details.x()+8,details.y()+3,details.width()-80,22};
        copy={details.right()-64,details.y()+3,28,22};
        toggle={details.right()-32,details.y()+3,26,22};
        parameters={details.x()+8,details.y()+28,details.width()-16,20};
        field={details.x()+6,details.y()+51,details.width()-12,std::max(24.,details.height()-57)};
    }
};
}
