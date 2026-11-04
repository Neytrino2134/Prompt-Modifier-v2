#pragma once
#include "GlassSurfaceEffect.h"
#include "Localization.h"
#include "VectorIcons.h"
#include "services/ImageDrop.h"
#include "canvas/NodeEntity.h"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMouseEvent>
#include <functional>
namespace UI {
// Pseudo node kind of the "image without a node" drop choice.
inline constexpr int kNodelessImageKind=10000;
// A drop target, not a modal popup: the source application retains its drag loop.
class LiveImageDropMenu final:public GlassPanel {
public:
    explicit LiveImageDropMenu(QWidget* parent):GlassPanel(parent,10) {
        setObjectName("liveImageDropMenu");setAcceptDrops(true);setFixedSize(244,216);hide();
    }
    QPoint dropAnchor;
    std::function<void(QDropEvent*,Canvas::NodeKind,QPoint)> dropped;
    std::function<void()> left;
protected:
    int row(QPointF p)const {const int i=int((p.y()-38)/34);return p.y()>=38&&i>=0&&i<5?i:-1;}
    void paintEvent(QPaintEvent* e)override {
        GlassPanel::paintEvent(e);QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Theme::color("#a6c9f0"));auto font=p.font();font.setBold(true);p.setFont(font);
        p.drawText(QRect(12,0,width()-24,36),Qt::AlignVCenter,I18n::text("Create node from image"));
        const QStringList titles={"Image Viewer","Image Input","AI Image Editor","Note — References","Image without a node"};
        const IconType icons[]={IconType::Eye,IconType::Image,IconType::CropPen,IconType::Document,IconType::Cube3D};
        for(int i=0;i<5;++i) {
            QRect r(6,38+i*34,width()-12,32);
            if(i==hovered){p.setPen(Qt::NoPen);p.setBrush(Theme::color("#007dbd"));p.drawRoundedRect(r,5,5);}
            VectorIcons::get(icons[i]).paint(&p,QRect(14,r.y()+7,18,18));p.setPen(Theme::color("#dce8f8"));
            p.drawText(r.adjusted(36,0,-6,0),Qt::AlignVCenter,I18n::text(titles[i]));
        }
    }
    void dragEnterEvent(QDragEnterEvent* e)override {if(Services::ImageDrop::canAccept(*e->mimeData())){e->setDropAction(Qt::CopyAction);e->accept();}}
    void dragMoveEvent(QDragMoveEvent* e)override {hovered=row(e->position());update();e->setDropAction(Qt::CopyAction);e->accept();}
    void dragLeaveEvent(QDragLeaveEvent* e)override {hovered=-1;hide();if(left)left();e->accept();}
    void dropEvent(QDropEvent* e)override {
        const int i=row(e->position());hovered=-1;hide();
        const Canvas::NodeKind kinds[]={Canvas::NodeKind::ImageViewer,Canvas::NodeKind::ImageInput,Canvas::NodeKind::ImageEditor,Canvas::NodeKind::Note,static_cast<Canvas::NodeKind>(kNodelessImageKind)};
        if(i>=0&&dropped)dropped(e,kinds[i],dropAnchor);else e->ignore();
        if(left)left();
    }
    void mousePressEvent(QMouseEvent* e)override {if(e->button()==Qt::LeftButton&&e->position().y()<36){dragging=true;offset=e->globalPosition().toPoint()-mapToGlobal(QPoint());}}
    void mouseMoveEvent(QMouseEvent* e)override {if(dragging)move(parentWidget()->mapFromGlobal(e->globalPosition().toPoint()-offset));}
    void mouseReleaseEvent(QMouseEvent*)override {dragging=false;}
private:
    int hovered=-1;bool dragging=false;QPoint offset;
};
}
