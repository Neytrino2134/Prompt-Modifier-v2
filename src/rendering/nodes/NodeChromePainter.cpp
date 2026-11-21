#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "canvas/ChatNodeLayout.h"
#include <QPainterPath>
#include <QLinearGradient>
#include "app/VectorIcons.h"
#include <QSvgRenderer>

namespace Rendering::Nodes {
namespace {
void control(QPainter& p,const QRectF& r,int id,bool hovered,bool active) {
    const bool danger=id==0 || id==7;
    const bool auxiliary=false;
    QColor fill=UI::Theme::color(QColor(20,36,56),auxiliary,true);
    if(active)fill=UI::Theme::color(QColor(0,125,189),auxiliary,true);
    if(hovered)fill=UI::Theme::color(danger?QColor(145,30,48):QColor(22,62,96),auxiliary,true);
    p.setPen(Qt::NoPen);p.setBrush(fill);p.drawRoundedRect(r,Canvas::NodeVisualGeometry::controlRadius,Canvas::NodeVisualGeometry::controlRadius);
    QColor icon=(hovered || active)?UI::Theme::color(235,247,255):UI::Theme::color(213,226,240);
    const auto c=r.center();
    p.save();p.translate(c);const double iconScale=r.width()/20.;p.scale(iconScale,iconScale);
    drawHeaderIcon(p,0,0,id,icon);p.restore();
}
}
void paintHiddenHeaderControl(const NodePaintContext& context) {
    if(!context.node.isHeaderHidden())return;
    auto& p=context.painter;const bool hovered=context.node.getHoveredHeaderButton()==12;
    if(!hovered)return;
    const auto r=Canvas::NodeHeaderLayout::restoreButton(context.width);p.save();
    control(p,r,12,true,false);p.restore();
}
void paintHeader(const NodePaintContext& context) {
    if(Canvas::NodePresentation::simple()) {
        auto& p=context.painter;p.save();
        p.fillRect(QRectF(0,0,context.width,context.headerHeight),UI::Theme::color(26,40,57));
        if(context.node.isHeaderHidden()){p.restore();return;}
        auto font=makeNodeFont(std::min(10.f*Canvas::NodePresentation::titleScale(),context.headerHeight*.3f),QFont::Bold);
        p.setFont(font);p.setPen(UI::Theme::color(235,241,250));
        const QRectF title(16,0,std::max(0.f,context.width-32),context.headerHeight);
        p.drawText(title,Qt::AlignVCenter|Qt::AlignLeft, UI::I18n::text(p.fontMetrics().elidedText(UI::I18n::text(QString::fromStdString(context.node.getTitle())),Qt::ElideRight,int(title.width()))));
        p.restore();return;
    }
    if(context.node.isHeaderHidden()) {
        auto& p=context.painter;p.save();
        QLinearGradient banner(0,0,0,context.headerHeight);banner.setColorAt(0,UI::Theme::color(26,40,57));banner.setColorAt(1,UI::Theme::color(18,29,44));
        p.fillRect(QRectF(0,0,context.width,context.headerHeight),banner);
        p.setPen(QPen(UI::Theme::color(45,65,86),0.8));
        p.drawLine(QPointF(0,context.headerHeight-0.5),QPointF(context.width,context.headerHeight-0.5));
        p.restore();return;
    }
    auto& p=context.painter;const auto& node=context.node;
    const float nw=context.width,hdrH=context.headerHeight;
    const Canvas::NodeHeaderLayout layout(nw,node.headerHostControls());
    p.save();
    QLinearGradient banner(0,0,0,hdrH);banner.setColorAt(0,UI::Theme::color(26,40,57));banner.setColorAt(1,UI::Theme::color(18,29,44));
    p.fillRect(QRectF(0,0,nw,hdrH),banner);
    p.setPen(QPen(UI::Theme::color(45,65,86),0.8));p.drawLine(QPointF(0,hdrH-0.5),QPointF(nw,hdrH-0.5));
    for(int id=0;id<13;++id) {
        // In a mini-app window the pin keeps the window on top; hosted nodes' detach button returns them.
        const bool active=id==11 && (node.isInWindow()?node.getProperty("window_on_top")=="1":node.isPinned());
        const int icon=(id==10 && node.isCollapsed())?13:(id==1 && node.isHosted())?14:id;
        const auto r=layout.button(id);
        if(r.isNull())continue; // collapsed behind the tools toggle
        control(p,r,icon,node.getHoveredHeaderButton()==id,active);
    }
    for(int index=0;index<layout.hostControls;++index) {
        // Window: size cycle and screen halves, as in the main window header.
        // Dock panel: move left/right, left/right half and maximize, as in the React dock header.
        const auto r=layout.windowButton(index);
        const bool hovered=node.getHoveredHeaderButton()==Canvas::NodeHeaderLayout::windowButtonId+index;
        const int command=node.hostCommand(index);
        const bool full=!node.isInWindow() && ((command==4 && node.dockSlot()==Canvas::DockSlot::Full && node.getProperty("dock_focus")!="1") || (command==5 && node.getProperty("dock_focus")=="1"));
        control(p,r,-1,hovered,full);
        // Same ink as the drawn header icons, so the theme's icon colours apply.
        const auto color=UI::Theme::icon((hovered||full)?UI::Theme::color(235,247,255):UI::Theme::color(213,226,240));
        if(!node.isInWindow() && command==5) {
            // Full Screen Focus: the same screen frame as the half-pin icons, filled completely.
            const double side=r.width()*.5;const QRectF frame(r.center()-QPointF(side/2,side/2),QSizeF(side,side));
            p.setPen(QPen(color,1.3));p.setBrush(Qt::NoBrush);p.drawRoundedRect(frame,2,2);
            p.setPen(Qt::NoPen);p.setBrush(color);
            p.drawRoundedRect(frame.adjusted(2.5,2.5,-2.5,-2.5),1,1);
            continue;
        }
        if(!node.isInWindow() && (command==2 || command==3)) {
            // Screen frame with the left or right half filled.
            const double side=r.width()*.5;const QRectF frame(r.center()-QPointF(side/2,side/2),QSizeF(side,side));
            p.setPen(QPen(color,1.3));p.setBrush(Qt::NoBrush);p.drawRoundedRect(frame,2,2);
            p.setPen(Qt::NoPen);p.setBrush(color);
            p.drawRoundedRect(QRectF(command==2?frame.left()+2.5:frame.center().x()+.5,frame.top()+2.5,frame.width()/2-3,frame.height()-5),1,1);
            continue;
        }
        const UI::IconType type=node.isInWindow()?(index==0?UI::IconType::WinSizeCycle:index==1?UI::IconType::ChevronLeft:UI::IconType::ChevronRight)
                                :(command==0?UI::IconType::ChevronLeft:command==1?UI::IconType::ChevronRight:command==5?UI::IconType::FullscreenBox:full?UI::IconType::WinRestore:UI::IconType::WinMaximize);
        auto svg=UI::VectorIcons::getSvgTemplate(type);
        svg.replace("COLOR",color.name());
        const double icon=r.width()*.55;
        QSvgRenderer(svg.toUtf8()).render(&p,QRectF(r.center()-QPointF(icon/2,icon/2),QSizeF(icon,icon)));
    }
    {
        // Tools toggle: Hide tools collapses the copy / paste group, More tools brings it back.
        const auto r=layout.button(Canvas::NodeHeaderLayout::toolsToggleId);
        const bool hovered=node.getHoveredHeaderButton()==Canvas::NodeHeaderLayout::toolsToggleId;
        control(p,r,-1,hovered,false);
        auto svg=UI::VectorIcons::getSvgTemplate(layout.toolsHidden?UI::IconType::MoreDots:UI::IconType::HideTools);
        svg.replace("COLOR",UI::Theme::icon(hovered?UI::Theme::color(235,247,255):UI::Theme::color(213,226,240)).name());
        const double icon=r.width()*.7;
        QSvgRenderer(svg.toUtf8()).render(&p,QRectF(r.center()-QPointF(icon/2,icon/2),QSizeF(icon,icon)));
    }
    const float buttonBottom=10+layout.size();
    p.setPen(QPen(UI::Theme::color(53,75,97),0.8));p.drawLine(QPointF(layout.title().left()-10,12),QPointF(layout.title().left()-10,buttonBottom-2));
    if(layout.hostControls && (layout.singleRow()||layout.hostOnTop())) { // divider before the host group on the top row
        const auto r=layout.windowButton(0);p.drawLine(QPointF(r.left()-5,14),QPointF(r.left()-5,buttonBottom-4));
    }
    if(layout.singleRow()) {
        for(int id:{5,2,0}) {
            if(layout.toolsHidden&&id==5)continue; // the whole group is collapsed
            const auto r=layout.button(id);p.drawLine(QPointF(r.left()-4,14),QPointF(r.left()-4,buttonBottom-4));
        }
    }
    else {
        p.setPen(QPen(UI::Theme::color(42,59,79),0.7));p.drawLine(QPointF(10,layout.secondRowY()-3),QPointF(nw-10,layout.secondRowY()-3));
        if(layout.hostControls && !layout.hostOnTop())p.drawLine(QPointF(10,layout.actionsRowY()-3),QPointF(nw-10,layout.actionsRowY()-3));
        // The action-group divider precedes Sever Connections on the top row.
        const auto sever=layout.button(2);
        p.setPen(QPen(UI::Theme::color(53,75,97),0.8));p.drawLine(QPointF(sever.left()-4,14),QPointF(sever.left()-4,buttonBottom-4));
        for(int id:{5}) {
            const auto r=layout.button(id);
            if(r.left()>10) {p.setPen(QPen(UI::Theme::color(51,71,93),0.7));p.drawLine(QPointF(r.left()-3,r.top()+7),QPointF(r.left()-3,r.bottom()-7));}
        }
    }
    QRectF titleRect=layout.title();
    if(node.getKind()==Canvas::NodeKind::ImageEditor && layout.hasStatusPills())titleRect.setWidth(std::max(0.,layout.statusPill(1).left()-titleRect.left()-8));
    const bool chatSwitch=node.getKind()==Canvas::NodeKind::GeminiChat && Canvas::ChatLayout(node).switchInHeader;
    if(chatSwitch)titleRect.setWidth(std::max(0.,Canvas::ChatLayout(node).headerSwitch.left()-titleRect.left()-8));
    p.setFont(makeNodeFont(std::min(10.5f*Canvas::NodePresentation::titleScale(),float(titleRect.height()*.65)),QFont::DemiBold));p.setPen(UI::Theme::color(235,241,250));
    p.drawText(titleRect,Qt::AlignVCenter|Qt::AlignLeft, UI::I18n::text(p.fontMetrics().elidedText(UI::I18n::text(QString::fromStdString(node.getTitle())),Qt::ElideRight,int(titleRect.width()))));
    if (chatSwitch) paintChatModelSwitch(p, node); // AI Chat: Flash / Pro lives in the header
    // Header Status Pills for ImageEditor
    if (node.getKind() == Canvas::NodeKind::ImageEditor && layout.hasStatusPills()) {
        const auto status=layout.statusPill(1);
        const auto &outputs=node.getEditorOutputImages();
        const bool hasOutput=!node.getOutputImagePath().empty()||std::any_of(outputs.begin(),outputs.end(),[](const auto &path){return !path.empty();});
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(19,78,74,160));p.drawRoundedRect(status,4,4);
        p.setFont(makeNodeFont(7.5f,QFont::DemiBold));p.setPen(UI::Theme::color(45,212,191));
        p.drawText(status,Qt::AlignCenter,UI::I18n::text(node.isGenerating()?"Generating...":hasOutput?"Done":"Ready"));
        for(int index:{0,2}) {
            const auto rect=layout.statusPill(index);
            const bool active=index==0&&node.isAutoInsertIntoNode();
            const bool hover=node.getHoveredEditorControl()==70+index;
            p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(hover?QColor(29,77,101):active?QColor(20,83,45,160):QColor(30,41,59)));
            p.drawRoundedRect(rect,4,4);
            const auto color=active?UI::Theme::color(74,222,128):UI::Theme::color(203,216,231);
            auto svg=UI::VectorIcons::getSvgTemplate(index==0?UI::IconType::PushPin:UI::IconType::Save);svg.replace("COLOR",color.name());
            QSvgRenderer renderer(svg.toUtf8());renderer.render(&p,QRectF(rect.center()-QPointF(6,6),QSizeF(12,12)));
        }
    }

    p.restore();
}

} // namespace Rendering::Nodes
