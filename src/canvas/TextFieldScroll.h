#pragma once
#include "CanvasTextController.h"
#include <algorithm>

namespace Canvas {
struct TextFieldScroll {
    QRectF track,thumb;
    float maximum,offset;
    TextFieldScroll(const NodeTextFieldSpec& spec,float height,float position) {
        track={spec.bounds.right()-11,spec.innerRect().top(),7,spec.innerRect().height()};
        maximum=std::max(0.f,height-float(spec.innerRect().height()));
        offset=std::clamp(position,0.f,maximum);
        const double h=std::min(track.height(),std::max(18.,track.height()*track.height()/std::max(1.f,height)));
        const double y=maximum>0?(track.height()-h)*offset/maximum:0;
        thumb={track.x(),track.y()+y,track.width(),h};
    }
    static TextFieldScroll measure(const NodeEntity& node,const NodeTextFieldSpec& spec,const CanvasTextController& controller) {
        if(controller.isFieldActive(node.getId(),spec.fieldKey)) {
            const auto* session=controller.getSession();
            return {spec,session->doc.documentHeight(),session->scrollY};
        }
        CanvasTextDocument doc;doc.setup(spec,CanvasTextController::fieldText(node,spec.fieldKey));
        return {spec,doc.documentHeight(),QString::fromStdString(node.getProperty("text_scroll_y_"+spec.fieldKey,"0")).toFloat()};
    }
    float position(float top) const {
        return float(std::clamp((top-track.top())/std::max(1.,track.height()-thumb.height()),0.,1.)*maximum);
    }
};
}
