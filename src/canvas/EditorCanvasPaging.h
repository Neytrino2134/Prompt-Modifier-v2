#pragma once
#include "NodeEntity.h"
#include "ImageEditorLayout.h"
#include <QRectF>
#include <QString>
#include <algorithm>
#include <cmath>

namespace Canvas {
// Shared by painting, clicking and dropping. Page state is part of the document.
struct EditorCanvasPaging {
    static constexpr int capacity=12, limit=64;
    static bool sourceB(const NodeEntity& n) { return n.getProperty("editor_source_bank","A")=="B"; }
    static const std::vector<std::string>& inputs(const NodeEntity& n) { return sourceB(n)?n.getEditorInputImagesB():n.getEditorInputImages(); }
    static std::string fallback(const NodeEntity& n) { return sourceB(n)?n.getImagePathB():n.getImagePathA(); }
    static std::vector<std::string> editableInputs(const NodeEntity& n) {auto result=inputs(n);if(result.empty() && !fallback(n).empty())result.push_back(fallback(n));return result;}
    static int inputCount(const NodeEntity& n) { return std::max(int(inputs(n).size()),fallback(n).empty()?0:1); }
    static std::vector<int> selectedSources(const NodeEntity& n) {
        std::vector<int> indices;const auto& paths=n.getEditorInputImages();
        const int count=std::min(limit,std::max(int(paths.size()),n.getImagePathA().empty()?0:1));
        for(int i=0;i<count;++i)if(n.isEditorInputChecked(i)&&!(i<int(paths.size())?paths[i]:n.getImagePathA()).empty())indices.push_back(i);
        return indices;
    }
    static int sourceIndex(const NodeEntity& n,int frame){const auto selected=selectedSources(n);return frame>=0&&frame<int(selected.size())?selected[frame]:-1;}
    static int outputCount(const NodeEntity& n) { return n.isSequenceMode()?int(selectedSources(n).size()):std::clamp(std::max(1,int(n.getEditorOutputImages().size())),1,limit); }
    static int pages(int count) { return std::max(1,(count+capacity-1)/capacity); }
    static std::string key(const NodeEntity& n,bool output) { return output?"editor_output_page":(sourceB(n)?"editor_input_page_b":"editor_input_page_a"); }
    static int columns(const NodeEntity& n,bool output){return ImageEditorLayout(n).galleryColumns(output);}
    static int visibleCapacity(const NodeEntity& n,bool output){return ImageEditorLayout(n).galleryCapacity(output);}
    static int pageCount(const NodeEntity& n,bool output) {const int count=output?outputCount(n):std::min(limit,inputCount(n)+1),cols=columns(n,output);return 1+std::max(0,(count-visibleCapacity(n,output)+cols-1)/cols);}
    static int page(const NodeEntity& n,bool output) { return std::clamp(QString::fromStdString(n.getProperty(key(n,output),"0")).toInt(),0,pageCount(n,output)-1); }
    static int index(const NodeEntity& n,bool output,int cell) { return page(n,output)*columns(n,output)+cell; }
    static void turn(NodeEntity& n,bool output,int delta) { n.setProperty(key(n,output),std::to_string(std::clamp(page(n,output)+delta,0,pageCount(n,output)-1))); }
    static QRectF scrollThumb(const NodeEntity& n,bool output) {
        const ImageEditorLayout layout(n);const auto track=layout.scrollTrack(output);
        const int steps=pageCount(n,output)-1,rows=layout.galleryRows(output);
        const double height=steps?std::min(track.height(),std::max(18.,track.height()*rows/(rows+steps))):track.height();
        return {track.x(),track.y()+(steps?(track.height()-height)*page(n,output)/steps:0),track.width(),height};
    }
    static void scrollTo(NodeEntity& n,bool output,double top) {
        const auto track=ImageEditorLayout(n).scrollTrack(output);const auto thumb=scrollThumb(n,output);
        const double travel=track.height()-thumb.height();
        const int row=travel>0?int(std::round((top-track.top())/travel*(pageCount(n,output)-1))):0;
        turn(n,output,row-page(n,output));
    }
    static QRectF bank(double y, double left=10) { return {left+8,y,96,26}; }
    static QRectF previous(double x,double y) { return {x,y,22,26}; }
    static QRectF next(double x,double y) { return {x+91,y,22,26}; }
    static QRectF label(double x,double y) { return {x+22,y,69,26}; }
    static int inputCell(const NodeEntity& n,const QPointF& local) {
        const ImageEditorLayout layout(n);
        for(int cell=0;cell<layout.galleryCapacity(false);++cell)if(layout.inputCard(cell).contains(local)){const int result=index(n,false,cell);return result<limit?result:-1;}
        return -1;
    }
};
}
