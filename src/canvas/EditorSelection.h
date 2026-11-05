#pragma once
#include "NodeEntity.h"
#include "EditorCanvasPaging.h"
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>
// One selection standard for the three image windows of the AI Image Editor (input A/B, output, history):
// click highlights a frame, Shift+click extends the highlighted range, Space toggles the check boxes of the range.
namespace Canvas::EditorSelection {
// Windows: 0 input A, 3 input B, 1 output, 2 history.
inline int inputWindow(const NodeEntity& n){return EditorCanvasPaging::sourceB(n)?3:0;}
inline std::string key(int win,char which){return "esel_"+std::to_string(win)+"_"+which;}
inline int legacy(const NodeEntity& n,int win) {
    if(win==0)return n.getSelectedSourceFrameIndex();
    if(win==3)return std::atoi(n.getProperty("editor_selected_b_index","0").c_str());
    return n.getEditorSelectedOutputIndex();
}
inline void range(const NodeEntity& n,int win,int& lo,int& hi) {
    const auto a=n.getProperty(key(win,'a'),""),b=n.getProperty(key(win,'b'),"");
    if(a.empty()||b.empty()){lo=hi=legacy(n,win);return;}
    const int x=std::atoi(a.c_str()),y=std::atoi(b.c_str());
    lo=std::min(x,y);hi=std::max(x,y);
}
inline bool highlighted(const NodeEntity& n,int win,int index) {int lo,hi;range(n,win,lo,hi);return index>=lo&&index<=hi;}
inline void select(NodeEntity& n,int win,int index,bool shift) {
    const bool has=!n.getProperty(key(win,'a'),"").empty();
    if(!shift)n.setProperty(key(win,'a'),std::to_string(index));
    else if(!has)n.setProperty(key(win,'a'),std::to_string(legacy(n,win)));
    n.setProperty(key(win,'b'),std::to_string(index));
    n.markDirty();
}
// Space on input / output windows: if every frame of the range is checked, uncheck them, otherwise check them all.
inline void toggleRange(NodeEntity& n,int win) {
    int lo,hi;range(n,win,lo,hi);
    const int count=win==1?EditorCanvasPaging::outputCount(n):EditorCanvasPaging::inputCount(n);
    hi=std::min(hi,count-1);lo=std::max(lo,0);
    if(hi<lo)return;
    const bool bankB=win==3;
    const auto checked=[&](int i){return win==1?n.isEditorOutputChecked(i):n.isEditorInputChecked(i,bankB);};
    bool all=true;for(int i=lo;i<=hi;++i)all=all&&checked(i);
    for(int i=lo;i<=hi;++i){if(win==1)n.setEditorOutputChecked(i,!all);else n.setEditorInputChecked(i,!all,bankB);}
    n.markDirty();
}
// History keeps its anchors as paths, so inserting new results does not move the range.
inline void historyRange(const NodeEntity& n,const std::vector<std::string>& history,int& lo,int& hi) {
    const auto find=[&](const char which)->int {
        const auto path=n.getProperty(key(2,which),"");
        const auto it=std::find(history.begin(),history.end(),path);
        return path.empty()||it==history.end()?-1:int(it-history.begin());
    };
    const int a=find('a'),b=find('b');
    if(a<0||b<0){lo=hi=-1;return;}
    lo=std::min(a,b);hi=std::max(a,b);
}
inline bool historyHighlighted(const NodeEntity& n,const std::vector<std::string>& history,int position) {
    int lo,hi;historyRange(n,history,lo,hi);return position>=lo&&position<=hi;
}
inline void selectHistory(NodeEntity& n,const std::vector<std::string>& history,const std::string& path,bool shift) {
    const bool has=!n.getProperty(key(2,'a'),"").empty()&&std::find(history.begin(),history.end(),n.getProperty(key(2,'a'),""))!=history.end();
    if(!shift||!has)n.setProperty(key(2,'a'),path);
    n.setProperty(key(2,'b'),path);
    n.markDirty();
}
inline void toggleHistoryRange(NodeEntity& n) {
    const auto history=n.getEditorHistory();int lo,hi;historyRange(n,history,lo,hi);
    if(lo<0)return;
    auto selected=n.getEditorHistorySelected();
    const auto in=[&](const std::string& p){return std::find(selected.begin(),selected.end(),p)!=selected.end();};
    bool all=true;for(int i=lo;i<=hi;++i)all=all&&in(history[i]);
    for(int i=lo;i<=hi;++i) {
        const auto& path=history[i];
        const auto it=std::find(selected.begin(),selected.end(),path);
        if(all){if(it!=selected.end())selected.erase(it);}
        else if(it==selected.end())selected.push_back(path);
    }
    n.setEditorHistorySelection(selected);
}
}
