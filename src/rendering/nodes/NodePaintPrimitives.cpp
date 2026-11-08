#include "app/ThemePalette.h"
#include "services/ModelCatalog.h"
#include "NodePaintPrimitives.h"
#include "rendering/NodeAppearance.h"
#include <QPainterPathStroker>
#include "app/Application.h"
#include "canvas/NodeLayout.h"
#include "canvas/CanvasTextDocument.h"
#include "canvas/CanvasTextController.h"
#include "canvas/TextFieldScroll.h"

namespace Rendering::Nodes {
void drawPromptToolbarIcon(QPainter& p, const QRectF& button, PromptToolbarIcon icon) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(button.center());
    const double designSize=icon==PromptToolbarIcon::Microphone?19.:
        icon==PromptToolbarIcon::Refresh?18.65:icon==PromptToolbarIcon::Trash?18.:16.;
    const double scale=14./designSize;
    p.scale(scale,scale);
    p.setPen(QPen(UI::Theme::color(102,215,250),1.7/scale,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    // Compact 14px glyphs preserve generous padding inside both prompt toolbars.
    switch(icon) {
    case PromptToolbarIcon::Library:
        p.drawRoundedRect(QRectF(-8,-8,16,16),2.5,2.5);
        p.drawLine(QPointF(-8,-3),QPointF(8,-3));
        p.drawLine(QPointF(-2,-3),QPointF(-2,8));break;
    case PromptToolbarIcon::Add:
        p.drawLine(QPointF(-8,0),QPointF(8,0));p.drawLine(QPointF(0,-8),QPointF(0,8));break;
    case PromptToolbarIcon::Trash: {
        p.drawLine(QPointF(-8,-6),QPointF(8,-6));
        p.drawPolyline(QPolygonF{QPointF(-3,-6),QPointF(-3,-9),QPointF(3,-9),QPointF(3,-6)});
        p.drawPolyline(QPolygonF{QPointF(-6,-6),QPointF(-5,9),QPointF(5,9),QPointF(6,-6)});
        p.drawLine(QPointF(-2,-2),QPointF(-2,5));p.drawLine(QPointF(2,-2),QPointF(2,5));break;
    }
    case PromptToolbarIcon::Refresh:
        p.drawArc(QRectF(-8,-8,16,16),-45*16,-270*16);
        p.drawPolyline(QPolygonF{QPointF(.65,-5.65),QPointF(5.65,-5.65),QPointF(5.65,-10.65)});break;
    case PromptToolbarIcon::Detach: // an arrow leaving a corner bracket
        p.drawPolyline(QPolygonF{QPointF(-8,-1),QPointF(-8,8),QPointF(1,8)});
        p.drawLine(QPointF(8,-8),QPointF(-1,1));
        p.drawPolyline(QPolygonF{QPointF(0,-8),QPointF(8,-8),QPointF(8,0)});break;
    case PromptToolbarIcon::Microphone:
        p.drawRoundedRect(QRectF(-4,-9,8,12),4,4);
        p.drawArc(QRectF(-8,-8,16,16),180*16,180*16);
        p.drawLine(QPointF(0,8),QPointF(0,10));p.drawLine(QPointF(-5,10),QPointF(5,10));break;
    }
    p.restore();
}

QRectF drawOriginalImagePreview(const NodePaintContext& context, const QImage& image,
                               const QString& path, const QRectF& container) {
    const QSize fitted = image.size().scaled(container.size().toSize(),Qt::KeepAspectRatio);
    const QRectF target(container.center()-QPointF(fitted.width()/2.0,fitted.height()/2.0),QSizeF(fitted));
    auto& painter = context.painter;
    if (context.imagePreviewSink && (*context.imagePreviewSink)(image,path,target,painter.brush().color())) {
        // The original GPU image is drawn behind the card. Punch out only its rounded
        // clipped aperture; subsequent badges, crop guides and buttons remain on top.
        painter.save();
        painter.setCompositionMode(QPainter::CompositionMode_Clear);
        painter.fillRect(target,Qt::transparent);
        painter.restore();
    } else {
        // Standalone CPU exports/tests preserve the existing card layout and rendering.
        painter.drawImage(target,image.scaled(fitted,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
    }
    return target;
}


void renderNodeTextField(
    QPainter& p,
    const Canvas::NodeEntity& node,
    const std::string& fieldKey,
    const Canvas::CanvasTextController* textController
) {
    auto fieldOpt = Canvas::NodeLayout::findTextField(node, fieldKey);
    if (!fieldOpt) return;
    const auto& spec = *fieldOpt;

    bool isActive = textController && textController->isFieldActive(node.getId(), fieldKey);
    const auto* session = isActive ? textController->getSession() : nullptr;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    // Background & Border
    p.setPen(QPen(UI::Theme::color(isActive ? spec.focusedBorderColor : spec.borderColor), isActive ? 1.2 : 1.0));
    p.setBrush(UI::Theme::color(spec.backgroundColor));
    p.drawRoundedRect(spec.bounds, spec.borderRadius, spec.borderRadius);

    // Text & Caret
    const auto scrollbar=[&](float height,float offset) {
        if(!spec.multiline||(node.getKind()!=Canvas::NodeKind::TextInput&&node.getKind()!=Canvas::NodeKind::PromptProcessor&&node.getKind()!=Canvas::NodeKind::ImageEditor&&node.getKind()!=Canvas::NodeKind::ImageViewer))return;
        const Canvas::TextFieldScroll scroll(spec,height,offset);
        if (scroll.maximum <= 0) return;
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(25,39,54));p.drawRoundedRect(scroll.track,3,3);
        p.setBrush(scroll.maximum>0?UI::Theme::primary():UI::Theme::color(67,85,105));p.drawRoundedRect(scroll.thumb,3,3);
    };
    if (session) {
        const_cast<Canvas::CanvasTextDocument&>(session->doc).draw(
            &p,
            spec.innerRect(),
            session->cursorPosition,
            session->anchorPosition,
            session->caretVisible,
            session->scrollY,
            session->scrollX
        );
        scrollbar(session->doc.documentHeight(),session->scrollY);
    } else {
        Canvas::CanvasTextDocument doc;
        const auto text=Canvas::CanvasTextController::fieldText(node,fieldKey);
        doc.setup(spec, text);
        const float x=std::clamp(QString::fromStdString(node.getProperty("text_scroll_x_"+fieldKey,"0")).toFloat(),0.f,std::max(0.f,doc.documentWidth()-float(spec.innerRect().width())));
        const float y=std::clamp(QString::fromStdString(node.getProperty("text_scroll_y_"+fieldKey,"0")).toFloat(),0.f,std::max(0.f,doc.documentHeight()-float(spec.innerRect().height())));
        doc.draw(&p, spec.innerRect(), -1, -1, false, y,x);
        scrollbar(doc.documentHeight(),y);
    }

    p.restore();
}

QFont makeNodeFont(float pointSize, QFont::Weight weight) {
    return App::Application::getMainFont(pointSize*App::Application::getMainFontSize()/10.f, weight);
}

QString getModelDisplayName(const std::string& modelId) {return Services::Models::label(QString::fromStdString(modelId));}

namespace {
void filledHeaderIcon(QPainter& p,int id,const QColor& color) {
    QPainterPath silhouette,cutouts,lines;
    auto box=[&](QPainterPath& path,double x,double y,double w,double h,double r=0.7){path.addRoundedRect(QRectF(x,y,w,h),r,r);};
    auto line=[&](double x,double y,double xx,double yy){lines.moveTo(x,y);lines.lineTo(xx,yy);};
    switch(id) {
    case 0: line(-3.5,-3.5,3.5,3.5);line(3.5,-3.5,-3.5,3.5);break;
    case 1: lines.moveTo(0,-2.8);lines.lineTo(-3.8,-2.8);lines.lineTo(-3.8,3.8);lines.lineTo(2.8,3.8);lines.lineTo(2.8,0);line(-0.5,0.5,4,-4);line(0.8,-4,4,-4);line(4,-4,4,-0.8);break;
    case 2: silhouette.addEllipse(QPointF(-2.8,2.8),2,2);silhouette.addEllipse(QPointF(2.8,2.8),2,2);cutouts.addEllipse(QPointF(-2.8,2.8),0.85,0.85);cutouts.addEllipse(QPointF(2.8,2.8),0.85,0.85);line(-1.6,1.6,3.8,-4);line(1.6,1.6,-3.8,-4);break;
    case 3: box(silhouette,-3.8,-3.8,7.6,7.6);break;
    case 4: box(silhouette,-4,-4,8,8);cutouts.moveTo(-0.65,-2.4);cutouts.lineTo(0.65,-2.4);cutouts.lineTo(0.65,-0.65);cutouts.lineTo(2.4,-0.65);cutouts.lineTo(2.4,0.65);cutouts.lineTo(0.65,0.65);cutouts.lineTo(0.65,2.4);cutouts.lineTo(-0.65,2.4);cutouts.lineTo(-0.65,0.65);cutouts.lineTo(-2.4,0.65);cutouts.lineTo(-2.4,-0.65);cutouts.lineTo(-0.65,-0.65);cutouts.closeSubpath();break;
    case 5: box(silhouette,-4.4,-2.4,6.2,6.8);box(cutouts,-3.2,-1.2,3.8,4.4);box(silhouette,-1.5,-4.3,6,6.7);break;
    case 6: box(silhouette,-3.8,-2.7,7.6,7.2);box(silhouette,-1.8,-4.3,3.6,2.5);box(cutouts,-0.9,-3.6,1.8,0.8,0.3);break;
    case 7: box(silhouette,-3,-2.3,6,6.6);box(cutouts,-1.65,-0.8,0.8,3.6,0.3);box(cutouts,0.85,-0.8,0.8,3.6,0.3);box(silhouette,-4.3,-3.3,8.6,1.2,0.4);box(silhouette,-1.6,-4.5,3.2,1.2,0.4);break;
    case 8: silhouette.moveTo(-4.4,4.4);silhouette.lineTo(-3.4,1.1);silhouette.lineTo(2.3,-4.4);silhouette.lineTo(4.4,-2.3);silhouette.lineTo(-1.1,3.4);silhouette.closeSubpath();cutouts.moveTo(1.3,-3.4);cutouts.lineTo(3.4,-1.3);cutouts.lineTo(2.8,-0.7);cutouts.lineTo(0.7,-2.8);cutouts.closeSubpath();break;
    case 9: {
        silhouette.addEllipse(QPointF(0,0),4.4,4.4);
        QPainterPath question;question.moveTo(-1.5,-1.6);question.cubicTo(-1.5,-3.4,2.1,-3.2,1.8,-1.2);question.cubicTo(1.7,-0.1,0,0.1,0,1);
        QPainterPathStroker stroke;stroke.setWidth(1.1);stroke.setCapStyle(Qt::RoundCap);cutouts=stroke.createStroke(question);cutouts.addEllipse(QPointF(0,2.5),0.65,0.65);break;
    }
    case 10: line(-3.7,1.8,0,-1.8);line(0,-1.8,3.7,1.8);break;
    case 13: line(-3.7,-1.8,0,1.8);line(0,1.8,3.7,-1.8);break;
    case 11: silhouette.moveTo(-2.6,-4);silhouette.lineTo(2.6,-4);silhouette.lineTo(1.7,-3);silhouette.lineTo(1.7,-0.5);silhouette.lineTo(3.5,1.2);silhouette.lineTo(-3.5,1.2);silhouette.lineTo(-1.7,-0.5);silhouette.lineTo(-1.7,-3);silhouette.closeSubpath();box(silhouette,-0.65,1,1.3,3.7,0.4);break;
    case 12: silhouette.moveTo(-5,0);silhouette.cubicTo(-2.3,-4.4,2.3,-4.4,5,0);silhouette.cubicTo(2.3,4.4,-2.3,4.4,-5,0);cutouts.addEllipse(QPointF(0,0),2,2);break;
    }
    QPainterPathStroker stroke;stroke.setWidth(id==2?1.4:1.7);stroke.setCapStyle(Qt::RoundCap);stroke.setJoinStyle(Qt::RoundJoin);
    // Preserve Bezier curves instead of boolean operations, which flatten circles
    // into polygons before supersampling and become visible at 300% canvas zoom.
    silhouette.addPath(cutouts.toReversed());silhouette.setFillRule(Qt::WindingFill);
    p.setPen(Qt::NoPen);p.setBrush(color);p.drawPath(silhouette);
    p.drawPath(stroke.createStroke(lines));
    if(id==12)p.drawEllipse(QPointF(0,0),1,1);
}
}
void drawHeaderIcon(QPainter& p,float cx,float cy,int iconIdx,const QColor& color) {
    p.save();p.translate(cx,cy);p.setRenderHint(QPainter::Antialiasing,true);
    const auto ink=UI::Theme::icon(color,iconIdx==5 || iconIdx==6 || iconIdx==4);
    if(NodeAppearance::filledIcons && iconIdx!=14) {filledHeaderIcon(p,iconIdx,ink);p.restore();return;}
    p.setPen(QPen(ink,1.1,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
    auto line=[&](double x,double y,double xx,double yy){p.drawLine(QPointF(x,y),QPointF(xx,yy));};
    switch(iconIdx) {
    case 0: line(-3.5,-3.5,3.5,3.5);line(3.5,-3.5,-3.5,3.5);break;
    case 1: {
        QPainterPath path;path.moveTo(0,-2.8);path.lineTo(-3.8,-2.8);path.lineTo(-3.8,3.8);path.lineTo(2.8,3.8);path.lineTo(2.8,0);p.drawPath(path);
        line(-0.5,0.5,4,-4);line(0.8,-4,4,-4);line(4,-4,4,-0.8);break;
    }
    case 14: { // Return to canvas: an arrow pointing into the square (the detach icon reversed).
        QPainterPath path;path.moveTo(0,-2.8);path.lineTo(-3.8,-2.8);path.lineTo(-3.8,3.8);path.lineTo(2.8,3.8);path.lineTo(2.8,0);p.drawPath(path);
        line(4,-4,-0.6,0.6);line(-0.6,0.6,-0.6,-2.4);line(-0.6,0.6,2.4,0.6);break;
    }
    case 2: p.drawEllipse(QPointF(-2.8,2.8),1.6,1.6);p.drawEllipse(QPointF(2.8,2.8),1.6,1.6);line(-1.6,1.6,3.8,-4);line(1.6,1.6,-3.8,-4);break;
    case 3: p.drawRoundedRect(QRectF(-3.6,-3.6,7.2,7.2),0.8,0.8);break;
    case 4: p.drawRoundedRect(QRectF(-3.7,-3.7,7.4,7.4),0.8,0.8);line(-2,0,2,0);line(0,-2,0,2);break;
    case 5: {
        QPainterPath back;back.moveTo(-2,-2);back.lineTo(-3.3,-2);back.quadTo(-4,-2,-4,-1.3);back.lineTo(-4,3.3);back.quadTo(-4,4,-3.3,4);back.lineTo(1.3,4);back.quadTo(2,4,2,3.3);back.lineTo(2,2);p.drawPath(back);
        p.drawRoundedRect(QRectF(-1.4,-4,5.4,6),0.7,0.7);break;
    }
    case 6: p.drawRoundedRect(QRectF(-3.5,-2.8,7,7),0.7,0.7);p.drawRoundedRect(QRectF(-1.7,-4.1,3.4,2),0.6,0.6);break;
    case 7: line(-4,-2.5,4,-2.5);p.drawRoundedRect(QRectF(-2.9,-2.5,5.8,6.6),0.7,0.7);p.drawRoundedRect(QRectF(-1.4,-4.2,2.8,1.7),0.4,0.4);line(-1,0,-1,2.5);line(1,0,1,2.5);break;
    case 8: {
        QPainterPath pencil;pencil.moveTo(-4,4);pencil.lineTo(-3.2,1.2);pencil.lineTo(2.4,-4.2);pencil.lineTo(4.1,-2.5);pencil.lineTo(-1.4,3.2);pencil.closeSubpath();p.drawPath(pencil);line(1.2,-3,2.9,-1.3);break;
    }
    case 9: {
        p.drawEllipse(QPointF(0,0),4.3,4.3);
        QPainterPath question;question.moveTo(-1.5,-1.5);question.cubicTo(-1.5,-3.2,2.1,-3.1,1.8,-1.2);question.cubicTo(1.7,-0.1,0,0.1,0,1);p.drawPath(question);p.drawPoint(QPointF(0,2.6));break;
    }
    case 10: line(-3.7,1.8,0,-1.8);line(0,-1.8,3.7,1.8);break;
    case 13: line(-3.7,-1.8,0,1.8);line(0,1.8,3.7,-1.8);break;
    case 11: {
        QPainterPath pin;pin.moveTo(-2.7,-4);pin.lineTo(2.7,-4);pin.moveTo(-1.7,-4);pin.lineTo(-1.7,-0.6);pin.lineTo(-3.3,1.1);pin.lineTo(3.3,1.1);pin.lineTo(1.7,-0.6);pin.lineTo(1.7,-4);pin.moveTo(0,1.1);pin.lineTo(0,4.4);p.drawPath(pin);break;
    }
    case 12: {
        QPainterPath eye;eye.moveTo(-4.8,0);eye.cubicTo(-2.3,-4,2.3,-4,4.8,0);eye.cubicTo(2.3,4,-2.3,4,-4.8,0);p.drawPath(eye);p.drawEllipse(QPointF(0,0),1.6,1.6);break;
    }
    }
    p.restore();
}

void drawImageActionBar(QPainter& p, const QRectF& imgContainer, int hoveredBtn, bool withDetach) {
    const int pillButtons = withDetach ? 5 : 3; // viewer: save, copy, detach, open in Image Input, clear
    float pillW = 76.0f + (pillButtons - 3) * 23.0f;
    float pillH = 26.0f;
    float pillX = imgContainer.right() - pillW - 6.0f;
    float pillY = imgContainer.top() + 6.0f;
    QRectF pillRect(pillX, pillY, pillW, pillH);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    // Dark slate background with subtle border matching the UI screenshot
    p.setPen(QPen(UI::Theme::color(51, 65, 85, 200), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42, 235));
    p.drawRoundedRect(pillRect, 6.0, 6.0);

    // 3 Buttons inside the pill:
    // Btn 0: Download (x: pillX + 4)
    // Btn 1: Copy (x: pillX + 27)
    // Btn 2: Close/Clear (x: pillX + 50)
    float btnW = 22.0f;
    float btnH = 20.0f;
    float btnY = pillY + 3.0f;

    for (int i = 0; i < pillButtons; ++i) {
        const bool clearSlot = i == pillButtons - 1;
        const bool detachSlot = withDetach && i == 2;
        const bool inputSlot = withDetach && i == 3;
        float btnX = pillX + 4.0f + (i * 23.0f);
        QRectF btnRect(btnX, btnY, btnW, btnH);
        bool isHovered = (hoveredBtn == i);

        if (isHovered) {
            p.setPen(Qt::NoPen);
            p.setBrush(clearSlot ? UI::Theme::color(239, 68, 68, 80) : UI::Theme::color(56, 189, 248, 70));
            p.drawRoundedRect(btnRect, 4.0, 4.0);
        }

        QColor iconCol = isHovered ? (clearSlot ? UI::Theme::color(248, 113, 113) : UI::Theme::color(255, 255, 255)) : UI::Theme::color(148, 163, 184);
        p.setPen(QPen(iconCol, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        float cx = btnRect.center().x();
        float cy = btnRect.center().y();

        if (i == 0) {
            // Download: arrow pointing down into tray
            p.drawLine(QPointF(cx, cy - 4.2), QPointF(cx, cy + 1.8));
            p.drawLine(QPointF(cx - 2.5, cy - 0.7), QPointF(cx, cy + 1.8));
            p.drawLine(QPointF(cx + 2.5, cy - 0.7), QPointF(cx, cy + 1.8));
            // Tray
            p.drawLine(QPointF(cx - 4.0, cy + 2.0), QPointF(cx - 4.0, cy + 4.5));
            p.drawLine(QPointF(cx - 4.0, cy + 4.5), QPointF(cx + 4.0, cy + 4.5));
            p.drawLine(QPointF(cx + 4.0, cy + 4.5), QPointF(cx + 4.0, cy + 2.0));
        } else if (i == 1) {
            // Copy: two overlapping rounded rectangles
            p.drawRoundedRect(QRectF(cx - 3.8, cy - 2.0, 5.2, 5.6), 1.0, 1.0);
            p.drawRoundedRect(QRectF(cx - 1.4, cy - 4.0, 5.2, 5.6), 1.0, 1.0);
        } else if (detachSlot) {
            // Detach to canvas: square with an arrow leaving its corner
            p.drawLine(QPointF(cx - 4.0, cy - 1.0), QPointF(cx - 4.0, cy + 4.0));
            p.drawLine(QPointF(cx - 4.0, cy + 4.0), QPointF(cx + 1.0, cy + 4.0));
            p.drawLine(QPointF(cx - 0.5, cy + 0.5), QPointF(cx + 4.0, cy - 4.0));
            p.drawLine(QPointF(cx + 0.5, cy - 4.0), QPointF(cx + 4.0, cy - 4.0));
            p.drawLine(QPointF(cx + 4.0, cy - 4.0), QPointF(cx + 4.0, cy - 0.5));
        } else if (inputSlot) {
            // Open in Image Input: a tray receiving a down arrow
            p.drawLine(QPointF(cx, cy - 4.5), QPointF(cx, cy + 1.5));
            p.drawLine(QPointF(cx - 2.5, cy - 1.0), QPointF(cx, cy + 1.5));
            p.drawLine(QPointF(cx + 2.5, cy - 1.0), QPointF(cx, cy + 1.5));
            p.drawRoundedRect(QRectF(cx - 4.5, cy + 2.5, 9.0, 2.5), 1.0, 1.0);
        } else if (clearSlot) {
            // Close / Clear: cross ✕
            p.drawLine(QPointF(cx - 2.8, cy - 2.8), QPointF(cx + 2.8, cy + 2.8));
            p.drawLine(QPointF(cx + 2.8, cy - 2.8), QPointF(cx - 2.8, cy + 2.8));
        }
    }

    p.restore();
}

} // namespace Rendering::Nodes
