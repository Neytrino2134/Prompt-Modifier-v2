#pragma once
#include "NodeEntity.h"
#include <QRectF>
#include <QStringList>
#include <algorithm>
namespace Canvas {
struct ImageEditorLayout {
    float leftX=20,leftW,rightX,rightW,contentY,contentH;
    float batchY,sequenceY,sequenceH,promptBarY,promptBarH,promptY,controlsY;
    inline static const QStringList quickRatios={"1:1","16:9","9:16","4:3"};
    inline static const QStringList quickResolutions={"512px","1K","2K","4K"};
    explicit ImageEditorLayout(const NodeEntity& node) {
        leftW=std::clamp(node.getBounds().width*.36f,300.f,380.f);rightX=leftX+leftW+16;rightW=node.getBounds().width-rightX-24;
        contentY=node.getHeaderHeight()+12;contentH=node.getBounds().height-contentY-40;
        batchY=contentY+26+6+3*58+2*4+8;
        sequenceY=batchY+56+8;sequenceH=node.isSequenceMode()?148:64;
        promptBarY=sequenceY+sequenceH+8;
        promptBarH=38.f;
        promptY=promptBarY+promptBarH+8;
        controlsY=contentY+contentH-260;
    }
    QRectF model() const {return {rightX,controlsY,rightW,52};}
    QRectF ratioPanel() const {return {rightX,controlsY+60,(rightW-10)/2,88};}
    QRectF resolutionPanel() const {return {rightX+(rightW+10)/2,controlsY+60,(rightW-10)/2,88};}
    QRectF option(int index) const {return {rightX+index*(rightW+8)/3,controlsY+156,(rightW-16)/3,48};}
    QRectF run() const {return {rightX,controlsY+212,rightW-54,40};}
    QRectF clear() const {return {rightX+rightW-44,controlsY+212,44,40};}
    QRectF quick(bool resolution,int index) const {
        const auto panel=resolution?resolutionPanel():ratioPanel();const auto width=(panel.width()-24-12)/4;
        return {panel.x()+12+index*(width+4),panel.y()+36,width,40};
    }
    QRectF more(bool resolution) const {const auto panel=resolution?resolutionPanel():ratioPanel();return {panel.right()-40,panel.y()+6,32,24};}
    QRectF batch() const {return {leftX,batchY,leftW,56};}
    QRectF sequence() const {return {leftX,sequenceY,leftW,sequenceH};}
    QRectF promptLibrary() const {return {leftX,promptBarY,leftW-168.f,promptBarH};}
    QRectF promptLibraryWindow() const {return {leftX+leftW-162.f,promptBarY,36.f,promptBarH};}
    QRectF promptAction(int index) const {return {leftX+leftW-162.f+(index+1)*42.f,promptBarY,36.f,promptBarH};}
    QRectF prompt() const {return {leftX,promptY,leftW,std::max(50.f,contentY+contentH-promptY)};}
    QRectF control(int id) const {
        switch(id){
            case 0:return model();
            case 1:return more(false);
            case 2:return more(true);
            case 3:return option(0);
            case 4:return option(1);
            case 5:return option(2);
            case 6:return run();
            case 7:return clear();
            case 30:return batch();
            case 31:return {leftX,sequenceY,leftW,56};
            case 50:return promptLibrary();
            case 51:return promptLibraryWindow();
            case 52:return promptAction(0);
            case 53:return promptAction(1);
            case 54:return promptAction(2);
        }
        if(id>=10 && id<14)return quick(false,id-10);
        if(id>=20 && id<24)return quick(true,id-20);
        if(id>=32 && id<35){if(sequenceH<=64)return {};return {leftX+8,sequenceY+56+(id-32)*28.f,leftW-16,24};}
        return {};
    }
    QRectF toolbar(int index) const {return {rightX+rightW-228+index*28,contentY+34,24,24};}
    int hoverAt(QPointF position,bool sequenceEnabled) const {
        const int control=controlAt(position,sequenceEnabled);if(control>=0)return control;
        for(int i=0;i<8;++i)if(toolbar(i).contains(position))return 40+i;
        return -1;
    }
    int controlAt(QPointF position,bool sequenceEnabled) const {
        for(int id:{0,1,2,3,4,5,6,7,10,11,12,13,20,21,22,23,30,31,50,51,52,53,54})if(control(id).contains(position))return id;
        if(sequenceEnabled)for(int id:{32,33,34})if(control(id).contains(position))return id;
        return -1;
    }
};
}
