#pragma once
#include "GlassSurfaceEffect.h"
#include "Localization.h"
#include "VectorIcons.h"
#include "services/ImageDrop.h"
#include "canvas/NodeEntity.h"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMouseEvent>
#include <QSettings>
#include <algorithm>
#include <functional>
namespace UI {
// Pseudo node kind of the "image without a node" drop choice.
inline constexpr int kNodelessImageKind=10000;
// Settings key of the node created by a plain (no Shift) image drop; index into imageDropKinds().
inline constexpr const char* kImageDropDefaultKey="interface/image_drop_default";
inline const Canvas::NodeKind* imageDropKinds() {
    static const Canvas::NodeKind kinds[]={Canvas::NodeKind::ImageViewer,Canvas::NodeKind::ImageInput,Canvas::NodeKind::ImageEditor,Canvas::NodeKind::Note,static_cast<Canvas::NodeKind>(kNodelessImageKind),Canvas::NodeKind::IconConverter};
    return kinds;
}
inline int imageDropDefaultIndex() {return std::clamp(QSettings("PromptModifier2","PromptModifierApp").value(kImageDropDefaultKey,0).toInt(),0,5);}
inline void setImageDropDefault(Canvas::NodeKind kind) {
    for(int i=0;i<6;++i)if(imageDropKinds()[i]==kind){QSettings("PromptModifier2","PromptModifierApp").setValue(kImageDropDefaultKey,i);return;}
}
// A drop target, not a modal popup: the source application retains its drag loop.
// Every row opens a child "Set by default" cell on its right: dropping there creates the node and makes it the
// default of the plain drop (the same setting as Settings → Interface → Default node).
class LiveImageDropMenu final:public GlassPanel {
public:
    explicit LiveImageDropMenu(QWidget* parent):GlassPanel(parent,10) {
        setObjectName("liveImageDropMenu");setAcceptDrops(true);setFixedSize(kMainWidth,250);hide();
    }
    QPoint dropAnchor;
    std::function<void(QDropEvent*,Canvas::NodeKind,QPoint,bool setDefault)> dropped;
    std::function<void()> left;
protected:
    static constexpr int kMainWidth=244,kSubWidth=156;
    int row(QPointF p)const {const int i=int((p.y()-38)/34);return p.y()>=38&&i>=0&&i<6?i:-1;}
    QRect rowRect(int i)const {return QRect(6,38+i*34,kMainWidth-12,32);}
    QRect subRect(int i)const {return QRect(kMainWidth+4,38+i*34,kSubWidth-10,32);}
    void setHovered(int i,bool sub) {
        hovered=i;subHovered=sub&&i>=0;
        setFixedSize(hovered>=0?kMainWidth+kSubWidth:kMainWidth,250);update();
    }
    void paintEvent(QPaintEvent* e)override {
        GlassPanel::paintEvent(e);QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Theme::color("#a6c9f0"));auto font=p.font();font.setBold(true);p.setFont(font);
        p.drawText(QRect(12,0,kMainWidth-24,36),Qt::AlignVCenter,I18n::text("Create node from image"));
        font.setBold(false);p.setFont(font);
        const QStringList titles={"Image Viewer","Image Input","AI Image Editor","Note — References","Image without a node","Icon Converter"};
        const IconType icons[]={IconType::Eye,IconType::Image,IconType::CropPen,IconType::Document,IconType::Cube3D,IconType::Grid2x2};
        const int current=imageDropDefaultIndex();
        for(int i=0;i<6;++i) {
            const QRect r=rowRect(i);
            if(i==hovered){p.setPen(Qt::NoPen);p.setBrush(Theme::color(subHovered?"#1e3a5a":"#007dbd"));p.drawRoundedRect(r,5,5);}
            VectorIcons::get(icons[i]).paint(&p,QRect(14,r.y()+7,18,18));p.setPen(Theme::color("#dce8f8"));
            p.drawText(r.adjusted(36,0,-22,0),Qt::AlignVCenter,I18n::text(titles[i]));
            if(i==current){p.setPen(Qt::NoPen);p.setBrush(Theme::color("#5eead4"));p.drawEllipse(QPointF(r.right()-10,r.center().y()+0.5),3.5,3.5);}
            else if(i==hovered){p.setPen(Theme::color("#dce8f8"));p.drawText(QRect(r.right()-18,r.y(),14,r.height()),Qt::AlignCenter,QStringLiteral("›"));}
        }
        if(hovered>=0) {
            p.setPen(QPen(Theme::color("#334155"),1));p.drawLine(kMainWidth,8,kMainWidth,height()-8);
            p.setPen(Theme::color("#8aa4c4"));
            p.drawText(QRect(kMainWidth+10,0,kSubWidth-20,36),Qt::AlignVCenter,I18n::text("Default node"));
            const QRect s=subRect(hovered);
            p.setPen(subHovered?Qt::NoPen:QPen(Theme::color("#334155"),1));p.setBrush(subHovered?Theme::color("#007dbd"):Theme::color("#18202c"));
            p.drawRoundedRect(s,5,5);
            p.setPen(Theme::color("#dce8f8"));
            p.drawText(s.adjusted(10,0,-6,0),Qt::AlignVCenter,I18n::text("Set by default"));
        }
    }
    void dragEnterEvent(QDragEnterEvent* e)override {if(Services::ImageDrop::canAccept(*e->mimeData())){e->setDropAction(Qt::CopyAction);e->accept();}}
    void dragMoveEvent(QDragMoveEvent* e)override {
        const QPointF pos=e->position();
        if(pos.x()<kMainWidth)setHovered(row(pos),false);
        else if(hovered>=0)setHovered(hovered,subRect(hovered).contains(pos.toPoint()));
        e->setDropAction(Qt::CopyAction);e->accept();
    }
    void dragLeaveEvent(QDragLeaveEvent* e)override {setHovered(-1,false);hide();if(left)left();e->accept();}
    void dropEvent(QDropEvent* e)override {
        const QPointF pos=e->position();
        int i=-1;bool setDefault=false;
        if(pos.x()<kMainWidth)i=row(pos);
        else if(hovered>=0&&subRect(hovered).contains(pos.toPoint())){i=hovered;setDefault=true;}
        setHovered(-1,false);hide();
        if(i>=0&&setDefault)setImageDropDefault(imageDropKinds()[i]);
        if(i>=0&&dropped)dropped(e,imageDropKinds()[i],dropAnchor,setDefault);else e->ignore();
        if(left)left();
    }
    void mousePressEvent(QMouseEvent* e)override {if(e->button()==Qt::LeftButton&&e->position().y()<36){dragging=true;offset=e->globalPosition().toPoint()-mapToGlobal(QPoint());}}
    void mouseMoveEvent(QMouseEvent* e)override {if(dragging)move(parentWidget()->mapFromGlobal(e->globalPosition().toPoint()-offset));}
    void mouseReleaseEvent(QMouseEvent*)override {dragging=false;}
private:
    int hovered=-1;bool subHovered=false;bool dragging=false;QPoint offset;
};
}
