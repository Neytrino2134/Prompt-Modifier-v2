#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "NodeEntity.h"
#include <QRectF>
#include <algorithm>

namespace Canvas {
// One node-local layout for rendering, text editing and pointer interaction.
struct ImageOutputLayout {
    float contentW, contentY, contentH;
    float actionRowH=34, batchBoxH=42, autoDownloadH=42;
    float aspectBoxH=30, aspectLabelH=14, modelBoxH=30, modelLabelH=14, promptBoxH=44, topBarH=22;
    float actionRowY,batchBoxY,autoDownloadY,aspectBoxY,aspectLabelY,modelBoxY,modelLabelY,promptBoxY,topBarY,imageBoxY,imageBoxH;
    explicit ImageOutputLayout(const NodeEntity& node) {
        contentW=node.getBounds().width-20;
        contentY=node.getHeaderHeight()+6;
        contentH=node.getBounds().height-node.getHeaderHeight()-16;
        actionRowY=contentY+contentH-actionRowH;
        batchBoxY=actionRowY-batchBoxH-8;
        autoDownloadY=batchBoxY-autoDownloadH-6;
        aspectBoxY=autoDownloadY-aspectBoxH-6;
        aspectLabelY=aspectBoxY-aspectLabelH-2;
        modelBoxY=aspectLabelY-modelBoxH-6;
        modelLabelY=modelBoxY-modelLabelH-2;
        promptBoxY=modelLabelY-promptBoxH-8;
        topBarY=contentY;
        imageBoxY=topBarY+topBarH+6;
        imageBoxH=std::max(60.0f,promptBoxY-imageBoxY-8);
    }
    QRectF imageRect() const { return {10,imageBoxY,contentW,imageBoxH}; }
    QRectF promptRect() const { return {10,promptBoxY,contentW,promptBoxH}; }
    QRectF ratioRect() const { return {10,aspectBoxY,contentW*.6f-3,aspectBoxH}; }
    QRectF resolutionRect() const { return {10+contentW*.6f+3,aspectBoxY,contentW*.4f-3,aspectBoxH}; }
    QRectF actionButton(int index) const {
        return {imageRect().right()-76-6+4+index*23,imageBoxY+6+3,22,20};
    }
    int actionAt(QPointF point) const {
        for(int i=0;i<3;++i) if(actionButton(i).contains(point)) return i;
        return -1;
    }
    QRectF centerCopy() const { return {imageRect().center().x()-36,imageRect().center().y()-16,32,32}; }
    QRectF centerSave() const { return {imageRect().center().x()+4,imageRect().center().y()-16,32,32}; }
    QRectF expandRatio(bool portrait) const { return {imageRect().right()-(portrait?44:86),imageRect().bottom()-24,38,18}; }
    Qt::CursorShape cursorAt(QPointF point,bool hasImage) const {
        if(promptRect().contains(point)) return Qt::IBeamCursor;
        if(QRectF(10,topBarY,86,topBarH).contains(point) || QRectF(10+contentW-96,topBarY,96,topBarH).contains(point)
           || QRectF(10,modelBoxY,contentW,modelBoxH).contains(point) || QRectF(10,aspectBoxY,contentW,aspectBoxH).contains(point)
           || QRectF(10,autoDownloadY,contentW,autoDownloadH).contains(point) || QRectF(10,batchBoxY,contentW,batchBoxH).contains(point)
           || QRectF(10,actionRowY,contentW-40,actionRowH).contains(point) || QRectF(10+contentW-34,actionRowY,34,actionRowH).contains(point)) return Qt::PointingHandCursor;
        if(hasImage && (actionAt(point)>=0 || centerCopy().contains(point) || centerSave().contains(point) || expandRatio(false).contains(point) || expandRatio(true).contains(point))) return Qt::PointingHandCursor;
        return Qt::ArrowCursor;
    }
};
}
