#pragma once
#include "NodeEntity.h"
#include "GalleryPreviewSize.h"
#include <QRectF>
#include <QStringList>
#include <algorithm>
namespace Canvas {
struct ImageEditorLayout {
    static std::string resultPath(const NodeEntity& node) {
        if(!node.getOutputImagePath().empty())return node.getOutputImagePath();
        const auto &images=node.getEditorOutputImages();
        return images.empty()?std::string():images.front();
    }
    float leftX=20,leftW,rightX,rightW,contentY,contentH;
    float batchY,sequenceY,sequenceH,promptBarY,promptBarH,promptY,controlsY;
    float lowerExtra=0,minLowerExtra=-52,maxLowerExtra=0; // the divider grows / shrinks the prompt block
    bool sourceBankB=false;
    bool sequenceEnabled=false, openai=false;
    float inputPreviewSize,outputPreviewSize,historyPreview=128;int historyCount=0,historyOffset=0;bool generating=false;float historyT=1.f;
    inline static const QStringList quickRatios={"1:1","16:9","9:16","4:3"};
    inline static const QStringList quickResolutions={"512px","1K","2K","4K"};
    explicit ImageEditorLayout(const NodeEntity& node) {
        inputPreviewSize=GalleryPreviewSize::get(node,false,128);
        outputPreviewSize=GalleryPreviewSize::get(node,true,128);
        sourceBankB=node.getProperty("editor_source_bank","A")=="B";
        sequenceEnabled=node.isSequenceMode();generating=node.isGenerating();historyT=float(std::atof(node.getProperty("editor_history_t","1").c_str()));historyPreview=float(GalleryPreviewSize::getKey(node,GalleryPreviewSize::historyKey(),128));historyOffset=std::atoi(node.getProperty("editor_history_scroll","0").c_str());{const auto& h=node.getProperty("editor_history","");historyCount=int(std::count(h.begin(),h.end(),'\n'));}
        openai=node.getProperty("provider","gemini")=="openai";
        thinking=!openai&&node.getModel()=="gemini-nano-banana-2.1";
        leftW=std::clamp(node.getBounds().width*.36f,300.f,560.f);rightX=leftX+leftW+16;rightW=node.getBounds().width-rightX-24;
        contentY=node.getHeaderHeight()+12;contentH=node.getBounds().height-contentY-40;
        sequenceH=120;
        promptBarH=38.f;
        // Divider position: extra height of the lower block (prompt box). The input window keeps at least 120.
        const float baseBatchY=contentY+contentH-132-8-promptBarH-8-sequenceH-8-64;
        maxLowerExtra=std::max(0.f,(baseBatchY-contentY-72)-120.f);
        lowerExtra=std::clamp(std::strtof(node.getProperty("editor_lower_extra","0").c_str(),nullptr),minLowerExtra,maxLowerExtra);
        promptY=contentY+contentH-132-lowerExtra;
        promptBarY=promptY-promptBarH-8;
        sequenceY=promptBarY-sequenceH-8;
        batchY=sequenceY-64;
        controlsY=contentY+contentH-196;
    }
    // Sequence mode runs only the checked input images: how many are checked right now (bank A).
    static int selectedInputCount(const NodeEntity& node) {
        auto images=node.getEditorInputImages();
        int count=0;
        const int total=std::min(64,int(images.size())+((images.empty()&&!node.getImagePathA().empty())?1:0));
        for(int i=0;i<total;++i)if(node.isEditorInputChecked(i)&&(images.empty()||!images[i].empty()))++count;
        return count;
    }
    // Favourite model per provider (node properties), defaults: Nano Banana 2.1 and GPT-Image-2.6 Flare.
    static std::string favoriteModel(const NodeEntity& node,bool openaiProvider) {
        return node.getProperty(openaiProvider?"fav_openai":"fav_gemini",openaiProvider?"gpt-image-2.6-flare":"gemini-nano-banana-2.1");
    }
    float modelButtonWidth() const {return std::min(150.f,rightW*.32f);}
    // The Models menu button sits on the left; the two favourite-model buttons follow it.
    QRectF model() const {return {rightX,controlsY,modelButtonWidth(),36};}
    QRectF favorite(int index) const {const float w=(rightW-modelButtonWidth()-16)/2;return {rightX+modelButtonWidth()+8+index*(w+8),controlsY,w,36};} // 0 Google, 1 OpenAI
    // Nano Banana 2.1 adds two panels to the row: thinking level and Google Search grounding.
    bool thinking=false;
    int panelCount() const {return openai?3:(thinking?4:2);}
    float panelGap() const {return panelCount()==2?10.f:8.f;}
    float panelWidth() const {return (rightW-(panelCount()-1)*panelGap())/panelCount();}
    QRectF panelAt(int index) const {const float w=panelWidth();return {rightX+index*(w+panelGap()),controlsY+44,w,88};}
    QRectF ratioPanel() const {return panelAt(0);}
    QRectF resolutionPanel() const {return panelAt(1);}
    QRectF qualityPanel() const {if(!openai)return {};return panelAt(2);}
    QRectF thinkingPanel() const {if(!thinking)return {};return panelAt(2);}
    QRectF searchPanel() const {if(!thinking)return {};return panelAt(3);}
    // Thinking levels (minimal / medium / high) and Web search (off / on) quick buttons, 2x2 grids like the narrow panels.
    QRectF thinkingQuick(int index) const {return quickIn(thinkingPanel(),index);}
    QRectF searchQuick(int index) const {return quickIn(searchPanel(),index);}
    QRectF providerButton(int index) const {const float w=std::clamp((leftW-146.f-152.f-6.f)/3.f,34.f,64.f);return {leftX+152.f+index*(w+2.f),contentY,w,26};} // 0 Comfy, 1 OpenAI, 2 Google
    QRectF option(int index) const {if(index!=0)return {};return {rightX,controlsY+140,104,48};} // Auto Download: floppy icon + switch
    QRectF run() const {return {rightX+112,controlsY+140,rightW-112,48};}
    QRectF clear() const {return {};}
    QRectF quickIn(const QRectF& panel,int index) const {
        if(!openai&&!thinking){const auto width=(panel.width()-24-12)/4;return {panel.x()+12+index*(width+4),panel.y()+36,width,40};}
        const float w=(panel.width()-24-4)/2;return {panel.x()+12+(index%2)*(w+4),panel.y()+30+(index/2)*28.f,w,25}; // 2x2 grid in the narrow panels
    }
    QRectF quick(bool resolution,int index) const {return quickIn(resolution?resolutionPanel():ratioPanel(),index);}
    QRectF qualityQuick(int index) const {return quickIn(qualityPanel(),index);}
    QRectF moreQuality() const {const auto panel=qualityPanel();return panel.isNull()?QRectF():QRectF(panel.right()-40,panel.y()+6,32,24);}
    QRectF more(bool resolution) const {const auto panel=resolution?resolutionPanel():ratioPanel();return {panel.right()-40,panel.y()+6,32,24};}
    QRectF batch() const {return {leftX,batchY,leftW,56};}
    QRectF sequence() const {return {leftX,sequenceY,leftW,sequenceH};}
    QRectF promptLibrary() const {return {leftX,promptBarY,leftW-210.f,promptBarH};}
    QRectF promptLibraryWindow() const {return {leftX+leftW-204.f,promptBarY,36.f,promptBarH};}
    QRectF promptAction(int index) const {return {leftX+leftW+(index==0?-162.f:-162.f+(index+1)*42.f),promptBarY,36.f,promptBarH};}
    QRectF promptClearText() const {return {leftX+leftW-120.f,promptBarY,36.f,promptBarH};}
    QRectF prompt() const {return {leftX,promptY,leftW,132+lowerExtra};}
    // Draggable divider between the input window and the settings / prompt block below it.
    QRectF divider() const {return {leftX,batchY-8,leftW,8};}
    QRectF inputViewport()const{return {leftX,contentY+64,leftW,std::max(48.f,batchY-contentY-72)};}
    QRectF selectionButton(bool output,int index)const{return {output?rightX+rightW-122+index*30:leftX+leftW-148+index*30,output?contentY:contentY+32,26,26};} // input side: right part of the row, left of the size buttons
    QRectF clearOutputs()const{return toolbar(8);}
    QRectF inputCard(int cell)const{return galleryCard(false,cell);}
    QRectF outputArea()const{const float top=contentY+(sequenceEnabled?66:32);return {rightX,top,rightW,std::max(64.f,controlsY-top-6)};}
    // Sequence mode: the output window is split by a horizontal divider; the lower part is the generation history.
    bool historyShown()const{return sequenceEnabled||historyCount>=2||(historyCount>=1&&generating);}
    float historyFullHeight()const{if(!historyShown())return 0;const auto a=outputArea();const float h=float(a.height()),room=h-64.f-8.f;if(room<56.f)return 0;return std::min(room,std::max(110.f,h*.4f));}
    float historyHeight()const{const float full=historyFullHeight();return full<=0?0.f:26.f+(full-26.f)*std::clamp(historyT,0.f,1.f);} // slides between the header bar and the full window
    QRectF outputViewport()const{auto a=outputArea();const float h=historyHeight();if(h>0)a.setHeight(a.height()-h-8.f);return a;}
    QRectF historyViewport()const{const float h=historyHeight();if(h<=0)return {};const auto a=outputArea();return {a.x(),a.bottom()-h,a.width(),h};}
    QRectF historyDivider()const{const auto v=historyViewport();return v.isEmpty()?QRectF():QRectF(v.x(),v.y()-8.f,v.width(),8.f);}
    float historyEdge()const{return std::clamp(std::min(historyPreview,historyFullHeight()-36.f),32.f,320.f);}
    int historyColumns()const{return std::max(1,int((historyViewport().width()-12.f+galleryGap())/(historyEdge()+galleryGap())));}
    int historyRows()const{return std::max(1,int((historyFullHeight()-30.f-6.f+galleryGap())/(historyEdge()+galleryGap())));}
    int historyCapacity()const{return historyViewport().isEmpty()||historyT<.05f?0:historyColumns()*historyRows();}
    int historyMaxOffset()const{if(historyViewport().isEmpty())return 0;const int rowsTotal=(historyCount+historyColumns()-1)/historyColumns();return std::max(0,rowsTotal-historyRows());}
    int historyFirst()const{return std::clamp(historyOffset,0,historyMaxOffset())*historyColumns();} // index (newest first) of the first visible cell
    int historyVisible()const{return std::clamp(historyCount-historyFirst(),0,historyCapacity());}
    QRectF historyCell(int i)const{const auto v=historyViewport();const int cols=historyColumns();const float edge=historyEdge();return {v.x()+6.f+(i%cols)*(edge+galleryGap()),v.y()+30.f+(i/cols)*(edge+galleryGap()),edge,edge};}
    // Header toolbar: 0 all, 1 none, 2 invert, 3 download, 4 zip, 5 note, 6 image input, 7 clear, 8 minus, 9 plus,
    // 10 to canvas without a node. Shown in groups (left to right): selection | saving | into nodes | clear | thumbnail size.
    static constexpr int kHistoryButtons=11;
    static constexpr int kHistoryOrder[kHistoryButtons]={0,1,2,3,4,5,6,10,7,8,9};
    static constexpr float kHistoryGroupGap=10.f;
    static constexpr bool historyGroupStart(int slot){return slot==3||slot==5||slot==8||slot==9;}
    static int historySlot(int i){for(int s=0;s<kHistoryButtons;++s)if(kHistoryOrder[s]==i)return s;return 0;}
    static int historyControlId(int i){return i==10?121:110+i;} // 120 is the hide / show toggle
    QRectF historyButtonAtSlot(int slot)const{
        const auto v=historyViewport();int gaps=0;for(int s=slot+1;s<kHistoryButtons;++s)if(historyGroupStart(s))++gaps;
        return {v.right()-4.f-24.f-(kHistoryButtons-slot)*28.f-gaps*kHistoryGroupGap,v.y()+1.f,24.f,24.f};
    }
    QRectF historyButton(int i)const{return historyButtonAtSlot(historySlot(i));}
    // x of the divider drawn before a group that starts at this slot
    float historyGroupDividerX(int slot)const{return float(historyButtonAtSlot(slot).left())-(4.f+kHistoryGroupGap)*.5f;}
    QRectF historyToggle()const{const auto v=historyViewport();return {v.right()-4.f-24.f,v.y()+1.f,24.f,24.f};} // hide / show the history window
    // Cell buttons, right to left: 0 close, 1 copy, 2 insert into Image Input.
    // Vertical action panel at the right edge of a cell (shown on hover): 0 close, 1 copy, 2 open in Image Input.
    float historyButtonSize(int i)const{return std::clamp((float(historyCell(i).height())-10.f-6.f)/3.f,14.f,24.f);}
    QRectF historyPanel(int i)const{const auto c=historyCell(i);const float b=historyButtonSize(i);return {c.right()-b-10.f,c.top()+4.f,b+6.f,b*3.f+6.f};}
    QRectF historyCellButton(int i,int k)const{const auto p=historyPanel(i);const float b=historyButtonSize(i);return {p.x()+3.f,p.y()+3.f+k*b,b,b};}
    QRectF historyCheckbox(int i)const{const auto c=historyCell(i);return {c.x()+4.f,c.y()+4.f,13.f,13.f};}    QRectF outputCard(int cell)const{
        if(sequenceEnabled)return galleryCard(true,cell);
        if(cell!=0)return {};
        const auto area=outputViewport().adjusted(6,6,-6,-6);
        const float factor=std::min(1.f,outputPreviewSize/128.f);
        return {area.center()-QPointF(area.width()*factor/2,area.height()*factor/2),QSizeF(area.width()*factor,area.height()*factor)};
    }
    QRectF previewSizeButton(bool output,bool plus)const{return {output?rightX+rightW-(plus?26:56):leftX+leftW-(plus?26:56),contentY+(output?0:32),26,26};} // square
    static constexpr float galleryGap(){return 6.f;}
    QRectF galleryRect(bool output)const{return (output?outputViewport():inputViewport()).adjusted(6,6,-20,-6);}
    QRectF scrollTrack(bool output)const{const auto r=output?outputViewport():inputViewport();return {r.right()-13,r.top()+6,8,r.height()-12};}
    int galleryColumns(bool output)const{if(output&&!sequenceEnabled)return 1;const auto r=galleryRect(output);return std::clamp(int((r.width()+galleryGap())/((output?outputPreviewSize:inputPreviewSize)+galleryGap())),1,12);}
    float galleryCardSize(bool output)const{const auto r=galleryRect(output);const int cols=galleryColumns(output);return std::max(24.f,std::min(float((r.width()-(cols-1)*galleryGap())/cols),float(r.height())));}
    int galleryRows(bool output)const{if(output&&!sequenceEnabled)return 1;return std::clamp(int((galleryRect(output).height()+galleryGap())/(galleryCardSize(output)+galleryGap())),1,64);}
    int galleryCapacity(bool output)const{return std::min(64,galleryRows(output)*galleryColumns(output));}
    QRectF galleryCard(bool output,int cell)const {
        const auto r=galleryRect(output);const int cols=galleryColumns(output);const float edge=galleryCardSize(output),pitch=edge+galleryGap();
        const qreal left=r.left()+(r.width()-(edge*cols+galleryGap()*(cols-1)))*.5;
        return {left+(cell%cols)*pitch,r.top()+(cell/cols)*pitch,edge,edge};
    }
    QRectF inputHeaderAction(int i)const{return {leftX+leftW-146+i*30.f,contentY,26,26};} // square buttons
    QRectF bankButton(int i)const{return {leftX+i*74.f,contentY,70,26};} // Input A / Input B switch
    QRectF inputClose(int cell) const {const auto r=inputCard(cell);return {r.right()-19,r.top()+3,16,16};}
    QRectF control(int id) const {
        switch(id){
            case 0:return model();
            case 1:return more(false);
            case 2:return more(true);
            case 3:return option(0);
            case 4:return moreQuality();
            case 6:return run();
            case 8:case 9:return favorite(id-8);
            case 30:return batch();
            case 31:return {leftX,sequenceY,leftW,56};
            case 50:return promptLibrary();
            case 51:return promptLibraryWindow();
            case 52:return promptAction(0);
            case 53:return promptAction(1);
            case 54:return promptAction(2);
            case 55:return promptClearText();
        }
        if(id>=140 && id<143)return providerButton(id-140);
        if(id>=150 && id<154)return qualityQuick(id-150);
        if(id>=160 && id<163)return thinkingQuick(id-160);
        if(id>=170 && id<172)return searchQuick(id-170);
        if(id>=10 && id<14)return quick(false,id-10);
        if(id>=20 && id<24)return quick(true,id-20);
        if(id==32||id==33)return {leftX+8,sequenceY+56+(id==33?0:28),leftW-16,24};
        return {};
    }
    float toolbarY() const {return contentY+(sequenceEnabled?34:2);}
    QRectF toolbar(int index) const {if(!sequenceEnabled)return {};return {rightX+rightW-256+index*28,toolbarY(),24,24};}
    QRectF rangeField(bool end) const {return {rightX+(end?120:24),toolbarY()+1,42,22};}
    QRectF rangeArrow(bool end,bool increment) const {const auto r=rangeField(end);return {increment?r.right():r.left()-18,r.top(),18,r.height()};}
    QRectF rangeApply() const {return {rightX+188,toolbarY()+1,24,22};}
    QRectF hoverRect(int id)const {
        if(id>=94&&id<=97)return previewSizeButton(id>=96,id%2);
        if(id==98)return divider();
        if(id>=110&&id<=119)return historyButton(id-110);
        if(id==121)return historyButton(10);
        if(id==120)return historyToggle();
        if(id>=3000)return historyCellButton((id-3000)/4,(id-3000)%4);
        if(id>=40&&id<=47)return toolbar(id-40);
        if(id>=60&&id<=62)return inputHeaderAction(id-60);
        if(id==88)return inputHeaderAction(3);
        if(id==89)return inputHeaderAction(4);
        if(id==63||id==64)return bankButton(id-63);
        if(id==65)return {rightX+rightW-168,contentY,113,26};
        if(id==66)return clearOutputs();
        if(id==67||id==68)return rangeField(id==68);
        if(id==69)return rangeApply();
        if(id>=90&&id<=93)return rangeArrow(id>=92,(id%2)==1);
        if(id>=80&&id<=85)return selectionButton(id>=83,(id-80)%3);
        if(id==86||id==87)return scrollTrack(id==87);
        if(id>=1000&&id<1064)return inputCard(id-1000);
        if(id>=2000&&id<2064)return outputCard(id-2000);
        return control(id);
    }
    int hoverAt(QPointF position,bool sequenceEnabled) const {
        for(int id=94;id<=97;++id)if(hoverRect(id).contains(position))return id;
        if(!historyViewport().isEmpty()&&historyToggle().contains(position))return 120;
        if(historyCapacity()>0&&historyViewport().contains(position)) {
            for(int i=0;i<kHistoryButtons;++i)if(historyButton(i).contains(position))return historyControlId(i);
            for(int i=0;i<historyVisible();++i){if(historyCell(i).contains(position)){for(int k=0;k<3;++k)if(historyCellButton(i,k).contains(position))return 3000+i*4+k;return 3000+i*4+3;}}
            return -1;
        }
        if(divider().adjusted(0,-3,0,3).contains(position))return 98;
        if(scrollTrack(false).adjusted(-3,0,3,0).contains(position))return 86;
        if(scrollTrack(true).adjusted(-3,0,3,0).contains(position))return 87;
        for(int id:{32,33})if(control(id).contains(position))return id;
        const int control=controlAt(position,sequenceEnabled);if(control>=0)return control;
        for(int i=0;i<8;++i)if(toolbar(i).contains(position))return 40+i;
        for(int i=0;i<3;++i)if(inputHeaderAction(i).contains(position))return 60+i;
        if(inputHeaderAction(3).contains(position))return 88;
        if(inputHeaderAction(4).contains(position))return 89;
        for(int i=0;i<2;++i)if(bankButton(i).contains(position))return 63+i;
        if(sequenceEnabled&&QRectF(rightX+rightW-168,contentY,113,26).contains(position))return 65;
        if(clearOutputs().contains(position))return 66;
        if(sequenceEnabled) {
            for(int id=67;id<=69;++id)if(hoverRect(id).contains(position))return id;
            for(int id=90;id<=93;++id)if(hoverRect(id).contains(position))return id;
        }
        for(int i=0;i<galleryCapacity(false);++i)if(inputCard(i).contains(position))return 1000+i;
        for(int i=0;i<galleryCapacity(true);++i)if(outputCard(i).contains(position))return 2000+i;
        return -1;
    }
    int controlAt(QPointF position,bool sequenceEnabled) const {
        for(int i=0;i<3;++i)if(selectionButton(false,i).contains(position))return 80+i;
        for(int id:{0,1,2,3,4,6,8,9,10,11,12,13,20,21,22,23,30,31,50,51,52,53,54,55,140,141,142,150,151,152,153})if(control(id).contains(position))return id;
        if(thinking)for(int id:{160,161,162,170,171})if(control(id).contains(position))return id;
        if(sequenceEnabled)for(int id:{32,33})if(control(id).contains(position))return id;
        return -1;
    }
};
}




