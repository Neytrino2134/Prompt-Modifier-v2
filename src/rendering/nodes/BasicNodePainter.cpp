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
    const auto winRect=layout.libraryWindow();button(winRect,4);
    drawPromptToolbarIcon(p,winRect,PromptToolbarIcon::Library);
    const PromptToolbarIcon actions[]={PromptToolbarIcon::Add,PromptToolbarIcon::Refresh,PromptToolbarIcon::Microphone};
    for(int i=0;i<3;++i) {const auto rect=layout.action(i);button(rect,i+1);drawPromptToolbarIcon(p,rect,actions[i]);}
    button(layout.clearText(),5);
    drawPromptToolbarIcon(p,layout.clearText(),PromptToolbarIcon::Trash);
    button(layout.detach(),6);
    drawPromptToolbarIcon(p,layout.detach(),PromptToolbarIcon::Detach);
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
    for(int i=0;i<2&&!l.hidden;++i) {
        auto r=l.tab(i);bool active=l.reference==(i==1);
        button(r,i,i?UI::IconType::Image:UI::IconType::Document,active);
        p.setFont(makeNodeFont(9,QFont::DemiBold));p.setPen(UI::Theme::color(226,238,249));
        // The icon sits at the left edge; tabs have centered text.
        p.fillRect(r.adjusted(28,3,-28,-3),UI::Theme::button(active?QColor(0,125,165):hovered==i?QColor(29,77,101):QColor(24,36,52)));
        icon({r.x()+6,r.y(),24,r.height()},i?UI::IconType::Image:UI::IconType::Document,UI::Theme::color(150,216,239));
        p.drawText(r.adjusted(30,0,-5,0),Qt::AlignCenter,UI::I18n::text(i?QString("References (%1)").arg(state.references.size()):QString("Note")));
    }
    if(!l.hidden) { // put the note's text on the canvas as a plain frame
        const auto r=l.detach();
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::button(hovered==17?QColor(29,77,101):QColor(24,36,52)));
        p.drawRoundedRect(r,5,5);
        drawPromptToolbarIcon(p,r,PromptToolbarIcon::Detach);
    }
    if(!l.reference&&l.hidden)renderNodeTextField(p,node,"content",context.textController);
    else if(!l.reference) {
        button(l.library(),2,UI::IconType::ChevronDown);
        p.fillRect(l.library().adjusted(3,3,-32,-3),UI::Theme::button(hovered==2?QColor(29,77,101):QColor(24,36,52)));
        icon({l.library().x()+5,l.library().y(),24,l.library().height()},UI::IconType::PromptDoc,UI::Theme::color(102,215,250));
        p.setFont(makeNodeFont(9,QFont::DemiBold));p.setPen(UI::Theme::color(222,238,255));
        p.drawText(l.library().adjusted(34,0,-25,0),Qt::AlignVCenter|Qt::AlignLeft,UI::I18n::text("Prompt Library"));
        icon({l.library().right()-28,l.library().y(),24,l.library().height()},UI::IconType::ChevronDown,UI::Theme::color(102,215,250));
        for(int i=0;i<8;++i) {
            const auto r=l.format(i);const bool active=(i==2&&state.style.isBold)||(i==3&&state.style.isItalic)||(i>=4&&i<=6&&state.style.textAlign==(i==4?"left":i==5?"center":"right"));
            button(r,3+i,i==0?UI::IconType::Minus:i==1?UI::IconType::Plus:i==7?UI::IconType::PalettePicker:UI::IconType::Lines,active);
            if(i>=2&&i<=6) {
                p.fillRect(r.adjusted(2,2,-2,-2),UI::Theme::button(active?QColor(0,125,165):hovered==3+i?QColor(29,77,101):QColor(24,36,52)));
                p.setPen(UI::Theme::color(220,235,248));
                if(i<=3){auto f=makeNodeFont(11,QFont::Bold);f.setItalic(i==3);p.setFont(f);p.drawText(r,Qt::AlignCenter,i==2?"B":"I");}
                else for(int row=0;row<4;++row){const float len=row%2?10:16;float left=i==4?r.left()+5:i==6?r.right()-5-len:r.center().x()-len/2;p.drawLine(QPointF(left,r.center().y()-6+row*4),QPointF(left+len,r.center().y()-6+row*4));}
            }
        }
        p.setFont(makeNodeFont(8));p.setPen(UI::Theme::color(148,172,196));
        p.drawText(l.sizeLabel(),Qt::AlignCenter,QString::number(state.style.fontSize)+" px");
        renderNodeTextField(p,node,"content",context.textController);
    } else {
        if(!l.hidden){p.setFont(makeNodeFont(8,QFont::DemiBold));p.setPen(UI::Theme::color(148,172,196));
        p.drawText(QRectF(12,l.y+36,std::max(20.f,l.width-234),28),Qt::AlignVCenter|Qt::AlignLeft,UI::I18n::text("Nested images"));
        button(l.action(15),15,UI::IconType::Minus);button(l.action(16),16,UI::IconType::Plus);
        button(l.action(11),11,UI::IconType::ArchiveBox);button(l.action(12),12,UI::IconType::Plus);
        button(l.action(13),13,UI::IconType::ChevronLeft);button(l.action(14),14,UI::IconType::ChevronRight);}
        const bool dropHot=hovered==12||node.getProperty("image_drop_hover","0")=="1";
        if(l.count==0) {
            const auto r=l.emptyZone();
            p.setPen(QPen(dropHot?UI::Theme::color(56,189,248):UI::Theme::color(46,65,86),dropHot?1.5:1,dropHot?Qt::SolidLine:Qt::DashLine));
            p.setBrush(dropHot?UI::Theme::color(22,40,58):UI::Theme::color(18,29,43));p.drawRoundedRect(r,8,8);
            auto svg=UI::VectorIcons::getSvgTemplate(UI::IconType::Image);svg.replace("COLOR",(dropHot?UI::Theme::color(56,189,248):UI::Theme::color(120,150,175)).name());
            QSvgRenderer renderer(svg.toUtf8());renderer.render(&p,QRectF(r.center().x()-14,r.center().y()-34,28,28));
            p.setFont(makeNodeFont(9,QFont::DemiBold));p.setPen(dropHot?UI::Theme::color(190,230,250):UI::Theme::color(120,140,160));
            p.drawText(QRectF(r.x(),r.center().y()+2,r.width(),24),Qt::AlignHCenter|Qt::AlignTop,UI::I18n::text("Drop images or click to add"));
        }
        for(int i=l.offset;i<=l.count&&i<l.offset+l.capacity()&&l.count>0;++i) {
            const auto r=l.card(i);
            if(i==l.count){const bool hot=dropHot;p.setPen(QPen(hot?UI::Theme::color(56,189,248):UI::Theme::color(61,87,111),hot?1.5:1,Qt::DashLine));p.setBrush(hot?UI::Theme::color(22,40,58):UI::Theme::color(18,29,43));p.drawRoundedRect(r,6,6);icon(r,UI::IconType::Plus,hot?UI::Theme::color(56,189,248):UI::Theme::color(120,184,210));continue;}
            const auto& item=state.references[i];
            p.setPen(QPen(UI::Theme::color(46,65,86),1));p.setBrush(UI::Theme::color(20,31,46));p.drawRoundedRect(r,6,6);
            button(l.remove(i),1000+i*10+1,UI::IconType::WinClose);
            button(l.copy(i),1000+i*10+2,UI::IconType::Copy);
            button(l.order(i),1000+i*10+3,UI::IconType::MoreDots);
            p.fillRect(l.order(i).adjusted(2,2,-2,-2),UI::Theme::button(hovered==1000+i*10+3?QColor(29,77,101):QColor(24,36,52)));
            p.setFont(makeNodeFont(8));p.setPen(UI::Theme::color(193,219,238));p.drawText(l.order(i),Qt::AlignCenter,QString::number(i+1));
            const auto path=QString::fromStdString(item.image);
            const auto image=Services::PreviewImageCache::instance().getAsync(path, 256, node.getId());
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
