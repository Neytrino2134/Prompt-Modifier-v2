#include "NodePaintPrimitives.h"
#include "rendering/NodeAppearance.h"
#include <QPainterPathStroker>
#include "app/Application.h"
#include "canvas/NodeLayout.h"
#include "canvas/CanvasTextDocument.h"
#include "canvas/CanvasTextController.h"

namespace Rendering::Nodes {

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
    p.setPen(QPen(isActive ? spec.focusedBorderColor : spec.borderColor, isActive ? 1.2 : 1.0));
    p.setBrush(spec.backgroundColor);
    p.drawRoundedRect(spec.bounds, spec.borderRadius, spec.borderRadius);

    // Text & Caret
    if (session) {
        const_cast<Canvas::CanvasTextDocument&>(session->doc).draw(
            &p,
            spec.innerRect(),
            session->cursorPosition,
            session->anchorPosition,
            session->caretVisible,
            session->scrollY
        );
    } else {
        Canvas::CanvasTextDocument doc;
        QString text;
        if (fieldKey == "instructions") {
            text = QString::fromStdString(node.getProperty("instructions", ""));
        } else if (fieldKey == "threed_prompt") {
            text = QString::fromStdString(node.getProperty("threed_prompt", ""));
            if (text.isEmpty()) text = QString::fromStdString(node.getContentText());
        } else {
            text = QString::fromStdString(node.getContentText());
        }
        doc.setup(spec, text);
        doc.draw(&p, spec.innerRect(), -1, -1, false, 0.0f);
    }

    p.restore();
}

QFont makeNodeFont(float pointSize, QFont::Weight weight) {
    return App::Application::getMainFont(pointSize, weight);
}

QString getModelDisplayName(const std::string& modelId) {
    if (modelId == "imagen-4.0-generate-001") return "Imagen 4.0 (Quality)";
    if (modelId == "imagen-4.0-ultra-generate-preview-06-06") return "Imagen 4.0 Ultra (Preview)";
    if (modelId == "imagen-3.0-generate-002" || modelId == "imagen-3") return "Imagen 3.0";
    if (modelId == "gemini-3-pro-image-preview") return "Gemini 3.0 Pro Image (Nano Banana Pro)";
    if (modelId == "gemini-3.1-flash-image") return "Gemini 3.1 Flash Image (Nano Banana 2)";
    if (modelId == "gemini-3.1-flash-image-preview") return "Gemini 3.1 Flash Image Preview (Nano Banana 2 Lite)";
    if (modelId == "gemini-2.5-flash-image") return "Gemini 2.5 Flash Image (Nano Banana)";
    if (modelId == "gpt-image-2.5-flare") return "GPT-Image-2.5 Flare (Fast / Primary)";
    if (modelId == "gpt-image-2.5-sunburst") return "GPT-Image-2.5 Sunburst (High Precision / Edits)";
    if (modelId == "gpt-image-2") return "GPT-Image-2 (OpenAI)";
    if (modelId == "dall-e-3") return "DALL·E 3 (OpenAI - Natural/HD)";
    if (modelId == "dall-e-2") return "DALL·E 2 (OpenAI - Fast)";
    if (modelId.empty()) return "Gemini 2.5 Flash Image (Nano Banana)";
    return QString::fromStdString(modelId);
}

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
    if(NodeAppearance::filledIcons) {filledHeaderIcon(p,iconIdx,color);p.restore();return;}
    p.setPen(QPen(color,1.1,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
    auto line=[&](double x,double y,double xx,double yy){p.drawLine(QPointF(x,y),QPointF(xx,yy));};
    switch(iconIdx) {
    case 0: line(-3.5,-3.5,3.5,3.5);line(3.5,-3.5,-3.5,3.5);break;
    case 1: {
        QPainterPath path;path.moveTo(0,-2.8);path.lineTo(-3.8,-2.8);path.lineTo(-3.8,3.8);path.lineTo(2.8,3.8);path.lineTo(2.8,0);p.drawPath(path);
        line(-0.5,0.5,4,-4);line(0.8,-4,4,-4);line(4,-4,4,-0.8);break;
    }
    case 2: p.drawEllipse(QPointF(-2.8,2.8),1.6,1.6);p.drawEllipse(QPointF(2.8,2.8),1.6,1.6);line(-1.6,1.6,3.8,-4);line(1.6,1.6,-3.8,-4);break;
    case 3: p.drawRoundedRect(QRectF(-3.6,-3.6,7.2,7.2),0.8,0.8);break;
    case 4: p.drawRoundedRect(QRectF(-3.7,-3.7,7.4,7.4),0.8,0.8);line(-2,0,2,0);line(0,-2,0,2);break;
    case 5: {
        QPainterPath back;back.moveTo(-2,-2);back.lineTo(-4,-2);back.lineTo(-4,4);back.lineTo(2,4);back.lineTo(2,2);p.drawPath(back);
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

void drawImageActionBar(QPainter& p, const QRectF& imgContainer, int hoveredBtn) {
    float pillW = 76.0f;
    float pillH = 26.0f;
    float pillX = imgContainer.right() - pillW - 6.0f;
    float pillY = imgContainer.top() + 6.0f;
    QRectF pillRect(pillX, pillY, pillW, pillH);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    // Dark slate background with subtle border matching the UI screenshot
    p.setPen(QPen(QColor(51, 65, 85, 200), 1.0));
    p.setBrush(QColor(15, 23, 42, 235));
    p.drawRoundedRect(pillRect, 6.0, 6.0);

    // 3 Buttons inside the pill:
    // Btn 0: Download (x: pillX + 4)
    // Btn 1: Copy (x: pillX + 27)
    // Btn 2: Close/Clear (x: pillX + 50)
    float btnW = 22.0f;
    float btnH = 20.0f;
    float btnY = pillY + 3.0f;

    for (int i = 0; i < 3; ++i) {
        float btnX = pillX + 4.0f + (i * 23.0f);
        QRectF btnRect(btnX, btnY, btnW, btnH);
        bool isHovered = (hoveredBtn == i);

        if (isHovered) {
            p.setPen(Qt::NoPen);
            p.setBrush(i == 2 ? QColor(239, 68, 68, 80) : QColor(56, 189, 248, 70));
            p.drawRoundedRect(btnRect, 4.0, 4.0);
        }

        QColor iconCol = isHovered ? (i == 2 ? QColor(248, 113, 113) : QColor(255, 255, 255)) : QColor(148, 163, 184);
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
        } else if (i == 2) {
            // Close / Clear: cross ✕
            p.drawLine(QPointF(cx - 2.8, cy - 2.8), QPointF(cx + 2.8, cy + 2.8));
            p.drawLine(QPointF(cx + 2.8, cy - 2.8), QPointF(cx - 2.8, cy + 2.8));
        }
    }

    p.restore();
}

} // namespace Rendering::Nodes
