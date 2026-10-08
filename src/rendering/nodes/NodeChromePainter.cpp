#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include <QPainterPath>
#include <QLinearGradient>

namespace Rendering::Nodes {
namespace {
void control(QPainter& p,const QRectF& r,int id,bool hovered,bool active) {
    const bool danger=id==0 || id==7;
    QColor edge=danger?QColor(103,47,57):QColor(48,69,91);
    QColor top=danger?QColor(36,29,40):QColor(25,39,56);
    QColor bottom=danger?QColor(27,26,36):QColor(17,28,42);
    if(hovered || active) {
        edge=danger?QColor(228,65,78):QColor(0,164,244);
        top=danger?QColor(96,35,48):QColor(16,86,136);
        bottom=danger?QColor(59,26,38):QColor(12,49,80);
    }
    QLinearGradient gradient(r.topLeft(),r.bottomLeft());gradient.setColorAt(0,top);gradient.setColorAt(1,bottom);
    p.setPen(QPen(edge,0.85));p.setBrush(gradient);p.drawRoundedRect(r,Canvas::NodeVisualGeometry::controlRadius,Canvas::NodeVisualGeometry::controlRadius);
    QColor icon=id==0?QColor(250,83,95):(active?QColor(56,189,248):QColor(213,226,240));
    if(hovered)icon=id==0?QColor(255,117,128):QColor(235,247,255);
    const auto c=r.center();
    p.save();p.translate(c);const double iconScale=std::min(1.65,r.width()/17.);p.scale(iconScale,iconScale);
    drawHeaderIcon(p,0,0,id,icon);p.restore();
}
}
void paintHiddenHeaderControl(const NodePaintContext& context) {
    if(!context.node.isHeaderHidden())return;
    auto& p=context.painter;const bool hovered=context.node.getHoveredHeaderButton()==12;
    const auto r=Canvas::NodeHeaderLayout::restoreButton();p.save();
    p.setPen(QPen(hovered?QColor(0,164,244):QColor(48,69,91),0.75));
    p.setBrush(hovered?QColor(16,65,99):QColor(18,29,43));const auto radius=std::min(3.f,Canvas::NodeVisualGeometry::controlRadius);p.drawRoundedRect(r,radius,radius);
    drawHeaderIcon(p,r.center().x(),r.center().y(),12,hovered?QColor(213,242,255):QColor(153,178,201));p.restore();
}
void paintHeader(const NodePaintContext& context) {
    if(context.node.isHeaderHidden()) {
        auto& p=context.painter;p.save();
        p.fillRect(QRectF(0,0,context.width,Canvas::NodeHeaderLayout::hiddenHeight),QColor(22,34,49));
        p.setPen(QPen(QColor(43,61,80),0.7));
        p.drawLine(QPointF(0,Canvas::NodeHeaderLayout::hiddenHeight-0.5),QPointF(context.width,Canvas::NodeHeaderLayout::hiddenHeight-0.5));
        p.restore();return;
    }
    auto& p=context.painter;const auto& node=context.node;
    const float nw=context.width,hdrH=context.headerHeight;
    const Canvas::NodeHeaderLayout layout(nw);
    p.save();
    QLinearGradient banner(0,0,0,hdrH);banner.setColorAt(0,QColor(26,40,57));banner.setColorAt(1,QColor(18,29,44));
    p.fillRect(QRectF(0,0,nw,hdrH),banner);
    p.setPen(QPen(QColor(45,65,86),0.8));p.drawLine(QPointF(0,hdrH-0.5),QPointF(nw,hdrH-0.5));
    for(int id=0;id<13;++id) {
        const bool active=id==11 && node.isPinned();
        const int icon=(id==10 && node.isCollapsed())?13:id;
        const auto r=layout.button(id);
        control(p,r,icon,node.getHoveredHeaderButton()==id,active);
    }
    const float buttonBottom=10+layout.size();
    p.setPen(QPen(QColor(53,75,97),0.8));p.drawLine(QPointF(layout.title().left()-10,12),QPointF(layout.title().left()-10,buttonBottom-2));
    if(layout.singleRow())for(int id:{5,2,0}) {
        const auto r=layout.button(id);p.drawLine(QPointF(r.left()-4,14),QPointF(r.left()-4,buttonBottom-4));
    }
    else {
        p.setPen(QPen(QColor(42,59,79),0.7));p.drawLine(QPointF(10,layout.secondRowY()-3),QPointF(nw-10,layout.secondRowY()-3));
        // The action-group divider precedes Sever Connections on the top row.
        const auto sever=layout.button(2);
        p.setPen(QPen(QColor(53,75,97),0.8));p.drawLine(QPointF(sever.left()-4,14),QPointF(sever.left()-4,buttonBottom-4));
        for(int id:{5}) {
            const auto r=layout.button(id);
            if(r.left()>10) {p.setPen(QPen(QColor(51,71,93),0.7));p.drawLine(QPointF(r.left()-3,r.top()+7),QPointF(r.left()-3,r.bottom()-7));}
        }
    }
    QRectF titleRect=layout.title();
    if(node.getKind()==Canvas::NodeKind::ImageEditor && layout.hasStatusPills())titleRect.setWidth(std::min(140.,layout.statusPill(0).left()-titleRect.left()-8));
    p.setFont(makeNodeFont(10.5f,QFont::DemiBold));p.setPen(QColor(235,241,250));
    p.drawText(titleRect,Qt::AlignVCenter|Qt::AlignLeft,p.fontMetrics().elidedText(QString::fromStdString(node.getTitle()),Qt::ElideRight,int(titleRect.width())));
    // Header Status Pills for ImageEditor
    if (node.getKind() == Canvas::NodeKind::ImageEditor && layout.hasStatusPills()) {
        float pillY = layout.statusPill(0).y();
        float pillH = 22.0f;

        // 1. Auto-insert into node pill
        float pill1X = layout.statusPill(0).x();
        float pill1W = 155.0f;
        QRectF p1(pill1X, pillY, pill1W, pillH);
        p.setPen(QPen(node.isAutoInsertIntoNode() ? QColor(34, 197, 94) : QColor(71, 85, 105), 1.0));
        p.setBrush(node.isAutoInsertIntoNode() ? QColor(20, 83, 45, 160) : QColor(30, 41, 59));
        p.drawRoundedRect(p1, 4.0, 4.0);

        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(node.isAutoInsertIntoNode() ? QColor(74, 222, 128) : QColor(148, 163, 184));
        p.drawText(p1, Qt::AlignCenter, node.isAutoInsertIntoNode() ? "✓ Auto-insert into node" : "○ Auto-insert off");

        // 2. Job done / Status pill
        float pill2X = pill1X + pill1W + 8.0f;
        float pill2W = 90.0f;
        QRectF p2(pill2X, pillY, pill2W, pillH);
        p.setPen(QPen(QColor(13, 148, 136), 1.0));
        p.setBrush(QColor(19, 78, 74, 160));
        p.drawRoundedRect(p2, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(QColor(45, 212, 191));
        p.drawText(p2, Qt::AlignCenter, node.isGenerating() ? "⏳ Running..." : "✓ Job done");

        // 3. Download pill
        float pill3X = pill2X + pill2W + 8.0f;
        float pill3W = 96.0f;
        QRectF p3(pill3X, pillY, pill3W, pillH);
        p.setPen(QPen(QColor(22, 163, 74), 1.0));
        p.setBrush(QColor(20, 83, 45, 160));
        p.drawRoundedRect(p3, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(QColor(74, 222, 128));
        p.drawText(p3, Qt::AlignCenter, node.getProperty("editor_create_zip", "0")=="1" ? "⬇ ZIP" : "⬇ Download");
    }

    p.restore();
}

} // namespace Rendering::Nodes
