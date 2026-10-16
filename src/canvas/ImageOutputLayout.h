#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "NodeEntity.h"
#include "services/ModelCatalog.h"
#include <QRectF>
#include <QStringList>
#include <algorithm>

namespace Canvas {
struct ImageOutputLayout {
    float contentW,contentY,contentH,scale;
    float actionRowH,batchBoxH,autoDownloadH,aspectBoxH,aspectLabelH=0,modelBoxH,modelLabelH=0,promptBoxH,topBarH=28;
    float actionRowY,batchBoxY,autoDownloadY,aspectBoxY,aspectLabelY,modelBoxY,modelLabelY,promptBoxY,topBarY,imageBoxY,imageBoxH;
    bool comfy,openai;QStringList ratioChoices,resolutionChoices;
    static constexpr float left=20;
    inline static const QStringList quickRatios={"1:1","16:9","9:16","4:3"};
    inline static const QStringList quickResolutions={"512px","1K","2K","4K"};
    explicit ImageOutputLayout(const NodeEntity& node) {
        comfy=node.getProvider()=="comfy-local";openai=!comfy && Services::Models::provider(QString::fromStdString(node.getModel()))=="openai";
        ratioChoices=quickRatios;resolutionChoices=Services::Models::resolutions(QString::fromStdString(node.getModel()));
        contentW=node.getBounds().width-40;contentY=node.getHeaderHeight()+12;
        contentH=node.getBounds().height-contentY-36;topBarY=contentY;imageBoxY=topBarY+topBarH+8;
        scale=std::clamp((node.getBounds().height-36-imageBoxY-68)/510.f,.45f,1.f);
        const float gap=8*scale;
        actionRowH=44*scale;batchBoxH=autoDownloadH=60*scale;aspectBoxH=comfy?0:98*scale;modelBoxH=60*scale;promptBoxH=86*scale;
        actionRowY=node.getBounds().height-36-actionRowH;
        batchBoxY=autoDownloadY=actionRowY-gap-batchBoxH;
        const float qualitySpace=openai?36*scale:0;
        aspectBoxY=batchBoxY-qualitySpace-(comfy?0:gap+aspectBoxH);aspectLabelY=aspectBoxY;
        modelBoxY=aspectBoxY-gap-modelBoxH;modelLabelY=modelBoxY;
        promptBoxY=modelBoxY-gap-promptBoxH;
        imageBoxH=std::max(40.f,promptBoxY-imageBoxY-gap-30*scale);
    }
    QRectF imageRect() const {return {left,imageBoxY,contentW,imageBoxH};}
    QRectF promptRect() const {return {left,promptBoxY,contentW,promptBoxH};}
    QRectF promptHeader() const {return {left,promptBoxY-30*scale,contentW,26*scale};}
    QRectF promptAction(int i) const {
        const auto r=promptHeader();const float side=r.height();
        return {r.right()-(3-i)*(side+5)+5,r.y(),side,side};
    }
    QRectF promptLibrary() const {
        const auto r=promptHeader();return {r.x(),r.y(),promptAction(0).left()-r.x()-7,r.height()};
    }
    QRectF modelRect() const {return {left,modelBoxY,contentW,modelBoxH};}
    QRectF ratioRect() const {return comfy?QRectF():QRectF(left,aspectBoxY,(contentW-10)/2,aspectBoxH);}
    QRectF resolutionRect() const {return comfy?QRectF():QRectF(left+(contentW+10)/2,aspectBoxY,(contentW-10)/2,aspectBoxH);}
    QRectF downloadRect() const {return {left,autoDownloadY,comfy?contentW:(contentW-10)/2,autoDownloadH};}
    QRectF batchRect() const {return comfy?QRectF():QRectF(left+(contentW+10)/2,batchBoxY,(contentW-10)/2,batchBoxH);}
    QRectF runRect() const {return {left,actionRowY,contentW-56,actionRowH};}
    QRectF chainRect() const {return {left+contentW-46,actionRowY,46,actionRowH};}
    QRectF providerRect() const {return {left,topBarY,(contentW-10)/2,topBarH};}
    QRectF comfyRect() const {return {left+(contentW+10)/2,topBarY,(contentW-10)/2,topBarH};}
    QRectF qualityRect() const {return openai?QRectF(left,batchBoxY-36*scale,contentW,28*scale):QRectF();}
    QRectF quick(bool resolution,int index) const {
        const auto choices=resolution?resolutionChoices:ratioChoices;
        if(comfy || index>=choices.size())return {};
        const auto panel=resolution?resolutionRect():ratioRect();const auto count=std::min(4,int(choices.size()));const auto width=(panel.width()-24-4*(count-1))/count;
        return {panel.x()+12+index*(width+4),panel.y()+42*scale,width,44*scale};
    }
    QRectF more(bool resolution) const {if(comfy)return {};const auto panel=resolution?resolutionRect():ratioRect();return {panel.right()-40,panel.y()+6*scale,32,26*scale};}
    QRectF control(int id) const {
        switch(id){case 0:return modelRect();case 1:return more(false);case 2:return more(true);case 3:return downloadRect();case 4:return batchRect();case 5:return qualityRect();case 6:return runRect();case 7:return chainRect();case 8:return providerRect();case 9:return comfyRect();case 33:return promptLibrary();}
        if(id>=10 && id<14)return quick(false,id-10);if(id>=20 && id<24)return quick(true,id-20);
        if(id>=30 && id<33)return promptAction(id-30);return {};
    }
    int controlAt(QPointF point) const {for(int id:{0,1,2,3,4,5,6,7,8,9,10,11,12,13,20,21,22,23,30,31,32,33})if(control(id).contains(point))return id;return -1;}
    QRectF actionButton(int index) const {return {imageRect().right()-76-6+4+index*23,imageBoxY+6+3,22,20};}
    int actionAt(QPointF point) const {for(int i=0;i<3;++i)if(actionButton(i).contains(point))return i;return -1;}
    QRectF centerCopy() const {return {imageRect().center().x()-36,imageRect().center().y()-16,32,32};}
    QRectF centerSave() const {return {imageRect().center().x()+4,imageRect().center().y()-16,32,32};}
    QRectF expandRatio(bool portrait) const {return comfy?QRectF():QRectF(imageRect().right()-(portrait?44:86),imageRect().bottom()-24,38,18);}
    Qt::CursorShape cursorAt(QPointF point,bool hasImage) const {
        if(promptRect().contains(point))return Qt::IBeamCursor;
        if(controlAt(point)>=0)return Qt::PointingHandCursor;
        if(hasImage && (actionAt(point)>=0 || centerCopy().contains(point) || centerSave().contains(point) || expandRatio(false).contains(point) || expandRatio(true).contains(point)))return Qt::PointingHandCursor;
        return Qt::ArrowCursor;
    }
};
}