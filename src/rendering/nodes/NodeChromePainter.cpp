#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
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
    if(hovered)fill=UI::Theme::color(danger?QColor(220,38,38):QColor(22,62,96),auxiliary,true);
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
    const auto r=Canvas::NodeHeaderLayout::restoreButton();p.save();
    p.setPen(QPen(hovered?UI::Theme::color(0,164,244):UI::Theme::color(48,69,91),0.75));
    p.setBrush(hovered?UI::Theme::color(16,65,99):UI::Theme::color(18,29,43));const auto radius=std::min(3.f,Canvas::NodeVisualGeometry::controlRadius);p.drawRoundedRect(r,radius,radius);
    drawHeaderIcon(p,r.center().x(),r.center().y(),12,hovered?UI::Theme::color(213,242,255):UI::Theme::color(153,178,201));p.restore();
}
void paintHeader(const NodePaintContext& context) {
    if(Canvas::NodePresentation::simple()) {
        auto& p=context.painter;p.save();
        p.fillRect(QRectF(0,0,context.width,context.headerHeight),UI::Theme::color(26,40,57));
        auto font=makeNodeFont(std::min(15.f*Canvas::NodePresentation::titleScale(),context.headerHeight*.42f),QFont::Bold);
        p.setFont(font);p.setPen(UI::Theme::color(235,241,250));
        const QRectF title(16,0,std::max(0.f,context.width-32),context.headerHeight);
        p.drawText(title,Qt::AlignVCenter|Qt::AlignLeft, UI::I18n::text(p.fontMetrics().elidedText(UI::I18n::text(QString::fromStdString(context.node.getTitle())),Qt::ElideRight,int(title.width()))));
        p.restore();return;
    }
    if(context.node.isHeaderHidden()) {
        auto& p=context.painter;p.save();
        p.fillRect(QRectF(0,0,context.width,Canvas::NodeHeaderLayout::hiddenHeight),UI::Theme::color(22,34,49));
        p.setPen(QPen(UI::Theme::color(43,61,80),0.7));
        p.drawLine(QPointF(0,Canvas::NodeHeaderLayout::hiddenHeight-0.5),QPointF(context.width,Canvas::NodeHeaderLayout::hiddenHeight-0.5));
        p.restore();return;
    }
    auto& p=context.painter;const auto& node=context.node;
    const float nw=context.width,hdrH=context.headerHeight;
    const Canvas::NodeHeaderLayout layout(nw);
    p.save();
    QLinearGradient banner(0,0,0,hdrH);banner.setColorAt(0,UI::Theme::color(26,40,57));banner.setColorAt(1,UI::Theme::color(18,29,44));
    p.fillRect(QRectF(0,0,nw,hdrH),banner);
    p.setPen(QPen(UI::Theme::color(45,65,86),0.8));p.drawLine(QPointF(0,hdrH-0.5),QPointF(nw,hdrH-0.5));
    for(int id=0;id<13;++id) {
        const bool active=id==11 && node.isPinned();
        const int icon=(id==10 && node.isCollapsed())?13:id;
        const auto r=layout.button(id);
        control(p,r,icon,node.getHoveredHeaderButton()==id,active);
    }
    const float buttonBottom=10+layout.size();
    p.setPen(QPen(UI::Theme::color(53,75,97),0.8));p.drawLine(QPointF(layout.title().left()-10,12),QPointF(layout.title().left()-10,buttonBottom-2));
    if(layout.singleRow())for(int id:{5,2,0}) {
        const auto r=layout.button(id);p.drawLine(QPointF(r.left()-4,14),QPointF(r.left()-4,buttonBottom-4));
    }
    else {
        p.setPen(QPen(UI::Theme::color(42,59,79),0.7));p.drawLine(QPointF(10,layout.secondRowY()-3),QPointF(nw-10,layout.secondRowY()-3));
        // The action-group divider precedes Sever Connections on the top row.
        const auto sever=layout.button(2);
        p.setPen(QPen(UI::Theme::color(53,75,97),0.8));p.drawLine(QPointF(sever.left()-4,14),QPointF(sever.left()-4,buttonBottom-4));
        for(int id:{5}) {
            const auto r=layout.button(id);
            if(r.left()>10) {p.setPen(QPen(UI::Theme::color(51,71,93),0.7));p.drawLine(QPointF(r.left()-3,r.top()+7),QPointF(r.left()-3,r.bottom()-7));}
        }
    }
    QRectF titleRect=layout.title();
    if(node.getKind()==Canvas::NodeKind::ImageEditor && layout.hasStatusPills())titleRect.setWidth(std::min(140.,layout.statusPill(0).left()-titleRect.left()-8));
    p.setFont(makeNodeFont(std::min(10.5f*Canvas::NodePresentation::titleScale(),float(titleRect.height()*.65)),QFont::DemiBold));p.setPen(UI::Theme::color(235,241,250));
    p.drawText(titleRect,Qt::AlignVCenter|Qt::AlignLeft, UI::I18n::text(p.fontMetrics().elidedText(UI::I18n::text(QString::fromStdString(node.getTitle())),Qt::ElideRight,int(titleRect.width()))));
    // Header Status Pills for ImageEditor
    if (node.getKind() == Canvas::NodeKind::ImageEditor && layout.hasStatusPills()) {
        auto icon=[&](QRectF rect,UI::IconType type){auto svg=UI::VectorIcons::getSvgTemplate(type);svg.replace("COLOR",UI::Theme::color(150,216,235).name());QSvgRenderer renderer(svg.toUtf8());renderer.render(&p,QRectF(rect.left()+5,rect.center().y()-6,12,12));};
        float pillY = layout.statusPill(0).y();
        float pillH = 22.0f;

        // 1. Auto-insert into node pill
        float pill1X = layout.statusPill(0).x();
        float pill1W = 155.0f;
        QRectF p1(pill1X, pillY, pill1W, pillH);
        p.setPen(QPen(node.isAutoInsertIntoNode() ? UI::Theme::color(34, 197, 94) : UI::Theme::color(71, 85, 105), 1.0));
        p.setBrush(node.isAutoInsertIntoNode() ? UI::Theme::color(20, 83, 45, 160) : UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(p1, 4.0, 4.0);
        if(node.getHoveredEditorControl()==70)p.fillRect(p1.adjusted(1,1,-1,-1),UI::Theme::color(29,77,101));

        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(node.isAutoInsertIntoNode() ? UI::Theme::color(74, 222, 128) : UI::Theme::color(148, 163, 184));
        icon(p1,UI::IconType::PushPin);
        p.drawText(p1.adjusted(20,0,-3,0), Qt::AlignCenter, UI::I18n::text(node.isAutoInsertIntoNode() ? "Auto-insert into node" : "Auto-insert off"));

        // 2. Job done / Status pill
        float pill2X = pill1X + pill1W + 8.0f;
        float pill2W = 90.0f;
        QRectF p2(pill2X, pillY, pill2W, pillH);
        p.setPen(QPen(UI::Theme::color(13, 148, 136), 1.0));
        p.setBrush(UI::Theme::color(19, 78, 74, 160));
        p.drawRoundedRect(p2, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(UI::Theme::color(45, 212, 191));
        icon(p2,UI::IconType::Clock);
        const auto& outputs=node.getEditorOutputImages();
        const bool hasOutput=std::any_of(outputs.begin(),outputs.end(),[](const auto& path){return !path.empty();});
        p.drawText(p2.adjusted(20,0,-3,0), Qt::AlignCenter, UI::I18n::text(node.isGenerating() ? "Running..." : hasOutput?"Job done":"Ready"));

        // 3. Download pill
        float pill3X = pill2X + pill2W + 8.0f;
        float pill3W = 96.0f;
        QRectF p3(pill3X, pillY, pill3W, pillH);
        p.setPen(QPen(UI::Theme::color(22, 163, 74), 1.0));
        p.setBrush(UI::Theme::color(20, 83, 45, 160));
        p.drawRoundedRect(p3, 4.0, 4.0);
        if(node.getHoveredEditorControl()==72)p.fillRect(p3.adjusted(1,1,-1,-1),UI::Theme::color(29,77,101));
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(UI::Theme::color(74, 222, 128));
        icon(p3,UI::IconType::Save);
        p.drawText(p3.adjusted(20,0,-3,0), Qt::AlignCenter, UI::I18n::text(node.getProperty("editor_create_zip", "0")=="1" ? "ZIP" : "Download"));
    }

    p.restore();
}

} // namespace Rendering::Nodes
