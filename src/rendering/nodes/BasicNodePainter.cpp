#include "canvas/NoteLayout.h"
#include "app/VectorIcons.h"
#include "services/PreviewImageCache.h"
#include <QFileInfo>
#include <QSvgRenderer>
#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "canvas/TextInputLayout.h"
#include "NodePaintPrimitives.h"
#include "core/text/TextNodeStates.h"
#include <QFile>

namespace Rendering::Nodes {

void paintTextInput(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const Canvas::TextInputLayout layout(node);
    auto button=[&](QRectF rect,int id){p.setPen(Qt::NoPen);p.setBrush(UI::Theme::button(node.getHoveredEditorControl()==id?QColor(29,77,101):QColor(24,36,52)));p.drawRoundedRect(rect,8,8);};
    button(layout.library(),0);p.setFont(makeNodeFont(11,QFont::DemiBold));p.setPen(UI::Theme::color(222,238,255));
    p.drawText(layout.library().adjusted(14,0,-24,0),Qt::AlignLeft|Qt::AlignVCenter, UI::I18n::text("Prompt Library"));
    p.setFont(makeNodeFont(9,QFont::DemiBold));p.setPen(UI::Theme::color(102,215,250));
    p.drawText(layout.library().adjusted(0,0,-12,0),Qt::AlignRight|Qt::AlignVCenter, UI::I18n::text("▾"));
    const auto winRect=layout.libraryWindow();button(winRect,4);const auto wc=winRect.center();
    p.setPen(QPen(UI::Theme::color(102,215,250),1.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(wc.x()-8,wc.y()-8,16,16),3,3);p.drawLine(wc+QPointF(-8,-3),wc+QPointF(8,-3));p.drawLine(wc+QPointF(-2,-3),wc+QPointF(-2,8));
    for(int i=0;i<3;++i) {
        const auto rect=layout.action(i);button(rect,i+1);const auto c=rect.center();p.setBrush(Qt::NoBrush);p.setPen(QPen(UI::Theme::color(102,215,250),1.8,Qt::SolidLine,Qt::RoundCap));
        if(i==0){p.drawLine(c+QPointF(-7,0),c+QPointF(7,0));p.drawLine(c+QPointF(0,-7),c+QPointF(0,7));}
        else if(i==1){p.drawArc(QRectF(c.x()-7,c.y()-7,14,14),45*16,280*16);p.drawLine(c+QPointF(2,-7),c+QPointF(7,-7));p.drawLine(c+QPointF(7,-7),c+QPointF(7,-2));}
        else {p.drawRoundedRect(QRectF(c.x()-4,c.y()-9,8,12),4,4);p.drawArc(QRectF(c.x()-8,c.y()-7,16,16),180*16,180*16);p.drawLine(c+QPointF(0,9),c+QPointF(0,13));p.drawLine(c+QPointF(-5,13),c+QPointF(5,13));}
    }

    button(layout.clearText(),5);
    UI::VectorIcons::get(UI::IconType::Trash,20,UI::Theme::primary().name()).paint(&p,layout.clearText().adjusted(10,11,-10,-11).toRect());
    // Multiline Text Area Box
    renderNodeTextField(p, node, "content", textController);
}

void paintNote(const NodePaintContext& context) {
    auto& p=context.painter;const auto& node=context.node;
    const auto state=Core::Text::NoteNodeState::fromNode(node);
    const Canvas::NoteLayout l(node,state);
    const int hovered=node.getHoveredEditorControl();
    auto icon=[&](QRectF r,UI::IconType type,QColor color) {
        auto svg=UI::VectorIcons::getSvgTemplate(type);svg.replace("COLOR",color.name());
        QSvgRenderer renderer(svg.toUtf8());
        renderer.render(&p,QRectF(r.center().x()-8,r.center().y()-8,16,16));
    };
    auto button=[&](QRectF r,int id,UI::IconType type,bool active=false) {
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::button(active?QColor(0,125,165):hovered==id?QColor(29,77,101):QColor(24,36,52)));
        p.drawRoundedRect(r,5,5);icon(r,type,UI::Theme::color(hovered==id?QColor(235,247,255):QColor(150,199,220)));
    };
    p.save();
    for(int i=0;i<2;++i) {
        auto r=l.tab(i);bool active=l.reference==(i==1);
        button(r,i,i?UI::IconType::Image:UI::IconType::Document,active);
        p.setFont(makeNodeFont(9,QFont::DemiBold));p.setPen(UI::Theme::color(226,238,249));
        // The icon sits at the left edge; tabs have centered text.
        p.fillRect(r.adjusted(28,3,-28,-3),UI::Theme::button(active?QColor(0,125,165):hovered==i?QColor(29,77,101):QColor(24,36,52)));
        icon({r.x()+6,r.y(),24,r.height()},i?UI::IconType::Image:UI::IconType::Document,UI::Theme::color(150,216,239));
        p.drawText(r.adjusted(30,0,-5,0),Qt::AlignCenter,UI::I18n::text(i?QString("References (%1)").arg(state.references.size()):QString("Note")));
    }
    if(!l.reference) {
        button(l.library(),2,UI::IconType::ChevronDown);
        p.fillRect(l.library().adjusted(3,3,-32,-3),UI::Theme::button(hovered==2?QColor(29,77,101):QColor(24,36,52)));
        icon({l.library().x()+5,l.library().y(),24,30},UI::IconType::PromptDoc,UI::Theme::color(102,215,250));
        p.setFont(makeNodeFont(9,QFont::DemiBold));p.setPen(UI::Theme::color(222,238,255));
        p.drawText(l.library().adjusted(34,0,-25,0),Qt::AlignVCenter|Qt::AlignLeft,UI::I18n::text("Prompt Library"));
        icon({l.library().right()-28,l.library().y(),24,30},UI::IconType::ChevronDown,UI::Theme::color(102,215,250));
        for(int i=0;i<8;++i) {
            const auto r=l.format(i);const bool active=(i==2&&state.style.isBold)||(i==3&&state.style.isItalic)||(i>=4&&i<=6&&state.style.textAlign==(i==4?"left":i==5?"center":"right"));
            button(r,3+i,i==0?UI::IconType::Minus:i==1?UI::IconType::Plus:i==7?UI::IconType::PalettePicker:UI::IconType::Lines,active);
            if(i>=2&&i<=6) {
                p.fillRect(r.adjusted(2,2,-2,-2),UI::Theme::button(active?QColor(0,125,165):hovered==3+i?QColor(29,77,101):QColor(24,36,52)));
                p.setPen(UI::Theme::color(220,235,248));
                if(i<=3){auto f=makeNodeFont(11,QFont::Bold);f.setItalic(i==3);p.setFont(f);p.drawText(r,Qt::AlignCenter,i==2?"B":"I");}
                else for(int row=0;row<4;++row){const float len=row%2?10:16;float left=i==4?r.left()+5:i==6?r.right()-5-len:r.center().x()-len/2;p.drawLine(QPointF(left,r.top()+8+row*4),QPointF(left+len,r.top()+8+row*4));}
            }
        }
        p.setFont(makeNodeFont(8));p.setPen(UI::Theme::color(148,172,196));
        p.drawText(QRectF(258,l.y+72,l.width-270,28),Qt::AlignCenter,QString::number(state.style.fontSize)+" px");
        renderNodeTextField(p,node,"content",context.textController);
    } else {
        p.setFont(makeNodeFont(8,QFont::DemiBold));p.setPen(UI::Theme::color(148,172,196));
        p.drawText(QRectF(12,l.y+36,std::max(20.f,l.width-170),28),Qt::AlignVCenter|Qt::AlignLeft,UI::I18n::text("Nested images"));
        button(l.action(11),11,UI::IconType::ArchiveBox);button(l.action(12),12,UI::IconType::Plus);
        button(l.action(13),13,UI::IconType::ChevronLeft);button(l.action(14),14,UI::IconType::ChevronRight);
        for(int i=l.offset;i<=l.count&&i<l.offset+l.capacity();++i) {
            const auto r=l.card(i);
            if(i==l.count){p.setPen(QPen(UI::Theme::color(61,87,111),1,Qt::DashLine));p.setBrush(UI::Theme::color(18,29,43));p.drawRoundedRect(r,6,6);icon(r,UI::IconType::Plus,UI::Theme::color(120,184,210));p.setFont(makeNodeFont(8));p.drawText(r.adjusted(0,r.height()/2+20,0,0),Qt::AlignHCenter|Qt::AlignTop,UI::I18n::text("Add images"));continue;}
            const auto& item=state.references[i];
            p.setPen(QPen(UI::Theme::color(46,65,86),1));p.setBrush(UI::Theme::color(20,31,46));p.drawRoundedRect(r,6,6);
            button(l.remove(i),1000+i*10+1,UI::IconType::WinClose);
            button(l.copy(i),1000+i*10+2,UI::IconType::Copy);
            button(l.order(i),1000+i*10+3,UI::IconType::MoreDots);
            p.fillRect(l.order(i).adjusted(2,2,-2,-2),UI::Theme::button(hovered==1000+i*10+3?QColor(29,77,101):QColor(24,36,52)));
            p.setFont(makeNodeFont(8));p.setPen(UI::Theme::color(193,219,238));p.drawText(l.order(i),Qt::AlignCenter,QString::number(i+1));
            const auto path=QString::fromStdString(item.image);
            const auto image=Services::PreviewImageCache::instance().getAsync(path,256);
            auto ir=l.image(i);
            if(!image.isNull()){const auto sz=QSizeF(image.size()).scaled(ir.size(),Qt::KeepAspectRatio);p.drawImage(QRectF(ir.center()-QPointF(sz.width()/2,sz.height()/2),sz),image);}
            else {icon(ir,UI::IconType::Image,UI::Theme::color(78,112,139));}
            p.setPen(Qt::NoPen);p.setBrush(QFileInfo::exists(path)?UI::Theme::color(16,185,129):QColor(239,100,100));p.drawEllipse(QPointF(r.left()+54,r.top()+15),3,3);
            if(hovered==1000+i*10){p.setBrush(Qt::NoBrush);p.setPen(QPen(UI::Theme::color(56,189,248),1.5));p.drawRoundedRect(ir,3,3);}
            renderNodeTextField(p,node,"note_caption_"+item.id,context.textController);
        }
    }
    p.restore();
}

void paintRerouteDot(const NodePaintContext& context) {
    auto& p = context.painter;
    const float nw = context.width;
    const float nh = context.height;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QRectF dotRect(4.0f, 4.0f, nw - 8.0f, nh - 8.0f);
    QRadialGradient grad(dotRect.center(), dotRect.width() * 0.5f);
    grad.setColorAt(0.0, UI::Theme::color(99, 102, 241, 240));
    grad.setColorAt(0.7, UI::Theme::color(79, 70, 229, 220));
    grad.setColorAt(1.0, UI::Theme::color(49, 46, 129, 200));
    p.setBrush(grad);
    p.setPen(QPen(UI::Theme::color(165, 180, 252), 1.5));
    p.drawEllipse(dotRect);
    p.restore();
}

void paintVideoPromptProcessor(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;

    renderNodeTextField(p, node, "content", textController);
    renderNodeTextField(p, node, "instructions", textController);
}

void paintDefault(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;

    renderNodeTextField(p, node, "content", textController);
}

} // namespace Rendering::Nodes
