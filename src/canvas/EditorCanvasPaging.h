#pragma once
#include "NodeEntity.h"
#include "ImageEditorLayout.h"
#include <QRectF>
#include <QString>
#include <algorithm>

namespace Canvas {
// Shared by painting, clicking and dropping. Page state is part of the document.
struct EditorCanvasPaging {
    static constexpr int capacity=12, limit=64;
    static bool sourceB(const NodeEntity& n) { return n.getProperty("editor_source_bank","A")=="B"; }
    static const std::vector<std::string>& inputs(const NodeEntity& n) { return sourceB(n)?n.getEditorInputImagesB():n.getEditorInputImages(); }
    static std::string fallback(const NodeEntity& n) { return sourceB(n)?n.getImagePathB():n.getImagePathA(); }
    static std::vector<std::string> editableInputs(const NodeEntity& n) {auto result=inputs(n);if(result.empty() && !fallback(n).empty())result.push_back(fallback(n));return result;}
    static int inputCount(const NodeEntity& n) { return std::max(int(inputs(n).size()),fallback(n).empty()?0:1); }
    static int outputCount(const NodeEntity& n) { return std::clamp(std::max(n.isSequenceMode()?n.getSequenceFrameCount():1,int(n.getEditorOutputImages().size())),1,limit); }
    static int pages(int count) { return std::max(1,(count+capacity-1)/capacity); }
    static std::string key(const NodeEntity& n,bool output) { return output?"editor_output_page":(sourceB(n)?"editor_input_page_b":"editor_input_page_a"); }
    static int pageCount(const NodeEntity& n,bool output) { return pages(output?outputCount(n):std::min(limit,inputCount(n)+1)); }
    static int page(const NodeEntity& n,bool output) { return std::clamp(QString::fromStdString(n.getProperty(key(n,output),"0")).toInt(),0,pageCount(n,output)-1); }
    static int index(const NodeEntity& n,bool output,int cell) { return page(n,output)*capacity+cell; }
    static void turn(NodeEntity& n,bool output,int delta) { n.setProperty(key(n,output),std::to_string(std::clamp(page(n,output)+delta,0,pageCount(n,output)-1))); }
    static QRectF bank(double y, double left=10) { return {left+8,y,118,26}; }
    static QRectF previous(double x,double y) { return {x,y,22,26}; }
    static QRectF next(double x,double y) { return {x+91,y,22,26}; }
    static QRectF label(double x,double y) { return {x+22,y,69,26}; }
    static int inputCell(const NodeEntity& n,const QPointF& local) {
        const ImageEditorLayout layout(n);
        const double y=layout.contentY+32, left=layout.leftX;
        const double pitchX=(layout.leftW-12)/4+4, pitchY=62;
        if(local.x()<left || local.x()>left+layout.leftW || local.y()<y || local.y()>y+182)return -1;
        const int col=int((local.x()-left)/pitchX),row=int((local.y()-y)/pitchY);
        if(col>=4 || row>=3 || local.x()-left-col*pitchX>pitchX-4 || local.y()-y-row*pitchY>58)return -1;
        const int result=index(n,false,row*4+col);return result<limit?result:-1;
    }
};
}
