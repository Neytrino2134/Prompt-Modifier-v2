#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "canvas/ImageOutputLayout.h"
#include <QJsonDocument>
#include <QJsonArray>
#include "services/ModelCatalog.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "rendering/ToggleAnimationManager.h"
#include <QPainterPath>
#include <QFile>
#include "services/PreviewImageCache.h"
#include <QImageReader>
#include "canvas/ImageViewerLayout.h"

namespace Rendering::Nodes {

void paintImageViewer(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const Canvas::ImageViewerLayout layout(node);
    const QRectF dropZone=layout.image;
    const auto metadata=QJsonDocument::fromJson(QByteArray::fromStdString(node.getProperty("image_generation_metadata","{}"))).object();
    p.setPen(QPen(UI::Theme::color(51,65,85),1));p.setBrush(UI::Theme::color(15,23,37));
    p.drawRoundedRect(layout.details,6,6);
    p.setFont(makeNodeFont(8.f));p.setPen(UI::Theme::color(180,205,230));
    QStringList parameters;
    for(const auto* key:{"model","resolution","quality","aspectRatio"})if(!metadata[key].toString().isEmpty())parameters<<metadata[key].toString();
    p.drawText(layout.heading,Qt::AlignLeft|Qt::AlignVCenter,UI::I18n::text(node.getProperty("viewer_ocr_text","").empty()?"Original prompt":"Recognized text"));
    p.setPen(Qt::NoPen);
    const int hoveredControl=node.getHoveredEditorControl();
    if(hoveredControl==9101||hoveredControl==9102||hoveredControl==9104||hoveredControl==9105){
        p.setBrush(UI::Theme::color(40,76,96));p.drawRoundedRect(hoveredControl==9101?layout.copy:hoveredControl==9102?layout.toggle:hoveredControl==9105?layout.vector:layout.ocr,4,4);
    }
    if(!layout.vector.isEmpty()) { // copy vector: a curve with its two anchor points
        const QPointF c=layout.vector.center();
        p.save();p.setPen(QPen(UI::Theme::color(180,205,230),1.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
        QPainterPath curve;curve.moveTo(c+QPointF(-6,4));curve.cubicTo(c+QPointF(-3,-8),c+QPointF(3,8),c+QPointF(6,-4));p.drawPath(curve);
        p.setBrush(UI::Theme::color(180,205,230));p.setPen(Qt::NoPen);
        p.drawRect(QRectF(c.x()-8,c.y()+2.5,3.2,3.2));p.drawRect(QRectF(c.x()+4.8,c.y()-5.7,3.2,3.2));
        p.restore();
    }
    p.setPen(UI::Theme::color(180,205,230));
    {   // Image to text: a "T" inside scan corners; dots while the model is working.
        const bool busy=node.getProperty("viewer_ocr_busy","0")=="1";
        const QPointF c=layout.ocr.center();
        p.save();p.setPen(QPen(UI::Theme::color(180,205,230),1.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
        for(int sx:{-1,1})for(int sy:{-1,1}){
            p.drawLine(c+QPointF(sx*7,sy*7),c+QPointF(sx*7,sy*3.5));p.drawLine(c+QPointF(sx*7,sy*7),c+QPointF(sx*3.5,sy*7));
        }
        if(busy){p.setPen(Qt::NoPen);p.setBrush(UI::Theme::primary());for(int i=-1;i<=1;++i)p.drawEllipse(c+QPointF(i*3.2,0),1.1,1.1);}
        else{p.drawLine(c+QPointF(-3,-3),c+QPointF(3,-3));p.drawLine(c+QPointF(0,-3),c+QPointF(0,4));}
        p.restore();
    }
    p.save();p.translate(layout.copy.center());p.scale(1.35,1.35);
    drawHeaderIcon(p,0,0,kHeaderCopyIcon,UI::Theme::color(180,205,230));p.restore();
    p.save();p.translate(layout.toggle.center());p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(180,205,230));
    QPolygonF arrow;arrow<<QPointF(-5.5,layout.collapsed?3.5:-3.5)<<QPointF(0,layout.collapsed?-3.5:3.5)<<QPointF(5.5,layout.collapsed?3.5:-3.5);
    p.drawPolygon(arrow);p.restore();
    if(layout.details.height()>80){
        p.save();p.setClipRect(layout.details.adjusted(1,1,-1,-1));
        p.drawText(layout.parameters,Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(parameters.isEmpty()?UI::I18n::text("No generation metadata"):parameters.join(" · "),Qt::ElideRight,int(layout.parameters.width())));
        renderNodeTextField(p,node,"viewer_prompt",context.textController);
        p.restore();
    }
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 21, 32));
    p.drawRoundedRect(dropZone, 6.0, 6.0);

    std::string imgPath = node.getImagePathA();
    if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
        QImage imgFile;
        QSize sourceSize;
        if(context.imagePreviewSink)sourceSize=QImageReader(QString::fromStdString(imgPath)).size();
        else {imgFile=Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(imgPath));sourceSize=imgFile.size();}
        if (sourceSize.isValid()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(dropZone.adjusted(2, 2, -2, -2), 5.0, 5.0);
            p.setClipPath(clip);
            if(context.imagePreviewSink) {
                const auto fitted=sourceSize.scaled(dropZone.size().toSize(),Qt::KeepAspectRatio);
                const QRectF target(dropZone.center()-QPointF(fitted.width()/2.,fitted.height()/2.),fitted);
                (*context.imagePreviewSink)({},QString::fromStdString(imgPath),target,p.brush().color());
                p.setCompositionMode(QPainter::CompositionMode_Clear);p.fillRect(target,Qt::transparent);
                p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            } else drawOriginalImagePreview(context,imgFile,QString::fromStdString(imgPath),dropZone);
            p.restore();

            // Resolution badge at bottom-left
            QString resText = QString("%1 × %2").arg(sourceSize.width()).arg(sourceSize.height());
            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            QFontMetrics fm(p.font());
            int badgeW = fm.horizontalAdvance(resText) + 12;
            int badgeH = 18;
            QRectF badgeRect(dropZone.x() + 8, dropZone.bottom() - badgeH - 8, badgeW, badgeH);
            p.setPen(Qt::NoPen);
            p.setBrush(UI::Theme::color(15, 23, 42, 200));
            p.drawRoundedRect(badgeRect, 4.0, 4.0);
            p.setPen(UI::Theme::color(148, 163, 184));
            p.drawText(badgeRect, Qt::AlignCenter, UI::I18n::text(resText));

            // Gallery navigation pill at bottom-right
            auto gallery = node.getGallerySources();
            if (gallery.size() > 1) {
                float pillW = 86.0f;
                float pillH = 20.0f;
                QRectF gPill(dropZone.right() - pillW - 8.0f, dropZone.bottom() - pillH - 8.0f, pillW, pillH);
                p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
                p.setBrush(UI::Theme::color(15, 23, 42, 220));
                p.drawRoundedRect(gPill, 4.0, 4.0);

                QRectF btnL(gPill.left(), gPill.top(), 22.0f, pillH);
                QRectF txtM(gPill.left() + 22.0f, gPill.top(), 42.0f, pillH);
                QRectF btnR(gPill.left() + 64.0f, gPill.top(), 22.0f, pillH);

                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(UI::Theme::color(56, 189, 248));
                p.drawText(btnL, Qt::AlignCenter, UI::I18n::text("◀"));
                p.drawText(btnR, Qt::AlignCenter, UI::I18n::text("▶"));
                p.setFont(makeNodeFont(6.8f, QFont::Normal));
                p.setPen(UI::Theme::color(226, 232, 240));
                p.drawText(txtM, Qt::AlignCenter, UI::I18n::text(QString("%1 / %2").arg(node.getGalleryIndex() + 1).arg(gallery.size())));
            }

            // Floating action pill at top-right when hovered
            if (node.isImageAreaHovered()) {
                drawImageActionBar(p, dropZone, node.getHoveredImageActionBtn(), true);
            }
        }
    } else {
        const float scale=std::clamp(node.getBounds().width/600.f,.85f,1.15f);
        // Dashed border placeholder container matching mockup
        const bool hovered=node.getHoveredEditorControl()==9103;
        p.setPen(QPen(hovered?UI::Theme::primary():UI::Theme::color(51, 65, 85), hovered?2.:1.5, Qt::DashLine));
        p.setBrush(UI::Theme::color(15, 23, 42, 140));
        p.drawRoundedRect(dropZone, 8.0, 8.0);

        // Center Icon & Text
        QPointF dzCenter = dropZone.center();
        float phIconY = dzCenter.y() - 36.0f * scale;

        // Image icon placeholder
        p.setPen(QPen(UI::Theme::color(100, 116, 139), 1.8));
        p.setBrush(Qt::NoBrush);
        QRectF phBox(dzCenter.x() - 18, phIconY - 14, 36, 28);
        p.drawRoundedRect(phBox, 3.0, 3.0);
        p.drawEllipse(QPointF(phBox.left() + 10, phBox.top() + 8), 3, 3);
        QPainterPath phMtn;
        phMtn.moveTo(phBox.left() + 4, phBox.bottom() - 4);
        phMtn.lineTo(phBox.left() + 16, phBox.top() + 12);
        phMtn.lineTo(phBox.left() + 24, phBox.top() + 18);
        phMtn.lineTo(phBox.left() + 32, phBox.bottom() - 4);
        p.drawPath(phMtn);

        p.setFont(makeNodeFont(9.0f * scale, QFont::DemiBold));
        p.setPen(UI::Theme::color(226, 232, 240));
        p.drawText(
            QRectF(dropZone.left(), phIconY + 18.0f * scale, dropZone.width(), 20.0f * scale),
            Qt::AlignCenter, UI::I18n::text("Drop image here"));

        p.setFont(makeNodeFont(7.5f * scale, QFont::Normal));
        p.setPen(UI::Theme::color(148, 163, 184));
        p.drawText(
            QRectF(dropZone.left(), phIconY + 36.0f * scale, dropZone.width(), 16.0f * scale),
            Qt::AlignCenter, UI::I18n::text("or click to browse"));

        // Subtitle formats
        p.setFont(makeNodeFont(6.8f * scale, QFont::Normal));
        p.setPen(UI::Theme::color(100, 116, 139));
        p.drawText(QRectF(dropZone.left(), phIconY + 62.0f * scale, dropZone.width(), 16.0f),
                   Qt::AlignCenter, UI::I18n::text("Drop files or paste an image"));
    }
}

void paintImageOutput(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const Canvas::ImageOutputLayout layout(node);
    auto button=[&](QRectF rect,QString text,int id,bool checked=false,bool enabled=true) {
        const bool hover=node.getHoveredEditorControl()==id && enabled;
        const bool auxiliary=false;
        const auto fill=UI::Theme::color(checked?QColor(0,126,174):hover?QColor(29,77,101):QColor(24,36,52),auxiliary,true);
        p.setPen(Qt::NoPen);p.setBrush(checked&&hover?fill.darker(118):fill);p.drawRoundedRect(rect,8,8); // selected buttons darken under the cursor
        p.setPen(enabled?UI::Theme::color(222,238,255):UI::Theme::color(78,94,113));p.setFont(makeNodeFont(layout.scale<.85?7.5f:9.f,QFont::DemiBold));
        p.drawText(rect.adjusted(3,0,-3,0),Qt::AlignCenter, UI::I18n::text(text));
    };
    auto panel=[&](QRectF rect){p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(18,29,43));p.drawRoundedRect(rect,9,9);};
    const auto provider=node.getProperty("provider","gemini");
    button(layout.providerRect(),Services::Models::provider(QString::fromStdString(node.getModel()))=="openai"?"OpenAI":"Gemini",8,!layout.comfy);
    button(layout.comfyRect(),"ComfyUI",9,layout.comfy);
    const auto quality=QString::fromStdString(node.getQuality()).toUpper();const auto format=QString::fromStdString(node.getOutputFormat()).toUpper();
    if(layout.openai)button(layout.qualityRect(),"OpenAI · "+quality+" · "+format+"  ›",5);

    // 1. Image Preview Box
    const auto imgContainer=layout.imageRect();
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(imgContainer, 6.0, 6.0);

    std::string dispImg = !node.getOutputImagePath().empty() ? node.getOutputImagePath() : node.getImagePathA();
    if (!dispImg.empty() && QFile::exists(QString::fromStdString(dispImg))) {
        QImage preview=Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(dispImg));
        if (!preview.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(imgContainer.adjusted(1, 1, -1, -1), 5.0, 5.0);
            p.setClipPath(clip);
            drawOriginalImagePreview(context,preview,QString::fromStdString(dispImg),imgContainer);
            p.restore();

            // Floating action pill at top-right when hovered
            if (node.isImageAreaHovered() && !node.isGenerating()) {
                drawImageActionBar(p, imgContainer, node.getHoveredImageActionBtn());

                // Centered large copy and download buttons (matching React)
                float cx = imgContainer.center().x();
                float cy = imgContainer.center().y();
                QRectF bigCopy(cx - 36, cy - 16, 32, 32);
                QRectF bigSave(cx + 4, cy - 16, 32, 32);
                p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
                p.setBrush(UI::Theme::color(15, 23, 42, 220));
                p.drawRoundedRect(bigCopy, 16.0, 16.0);
                p.drawRoundedRect(bigSave, 16.0, 16.0);
                // Single-color vector paths, matching the application's flat icons.
                p.setPen(QPen(UI::Theme::color(203,213,225),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                p.setBrush(Qt::NoBrush);
                const QPointF copyCenter=bigCopy.center(), saveCenter=bigSave.center();
                p.drawRoundedRect(QRectF(copyCenter.x()-6,copyCenter.y()-3,9,10),1.5,1.5);
                p.drawRoundedRect(QRectF(copyCenter.x()-2,copyCenter.y()-7,9,10),1.5,1.5);
                p.drawLine(saveCenter+QPointF(0,-7),saveCenter+QPointF(0,2));
                p.drawLine(saveCenter+QPointF(-4,-2),saveCenter+QPointF(0,2));
                p.drawLine(saveCenter+QPointF(4,-2),saveCenter+QPointF(0,2));
                QPainterPath tray;
                tray.moveTo(saveCenter+QPointF(-6,3)); tray.lineTo(saveCenter+QPointF(-6,7));
                tray.lineTo(saveCenter+QPointF(6,7)); tray.lineTo(saveCenter+QPointF(6,3));
                p.drawPath(tray);

                // Ratio expand pills at bottom right
                float exY = imgContainer.bottom() - 24.0f;
                QRectF exp169(imgContainer.right() - 86.0f, exY, 38.0f, 18.0f);
                QRectF exp916(imgContainer.right() - 44.0f, exY, 38.0f, 18.0f);
                p.setPen(QPen(UI::Theme::color(71, 85, 105), 1.0));
                p.setBrush(UI::Theme::color(15, 23, 42, 230));
                if(!layout.comfy){p.drawRoundedRect(exp169, 3.0, 3.0);p.drawRoundedRect(exp916, 3.0, 3.0);}
                p.setFont(makeNodeFont(6.8f, QFont::Bold));
                p.setPen(UI::Theme::color(226, 232, 240));
                if(!layout.comfy){p.drawText(exp169, Qt::AlignCenter, UI::I18n::text("16:9"));p.drawText(exp916, Qt::AlignCenter, UI::I18n::text("9:16"));}
            }
        }
    } else if (!node.isGenerating()) {
        p.setFont(makeNodeFont(9.0f));
        p.setPen(UI::Theme::color(100, 116, 139));
        p.drawText(imgContainer, Qt::AlignCenter, UI::I18n::text("Image will appear here"));
    }

    // Generating overlay: the spinner is a cached GPU sprite at the centre; only the caption is painted here.
    if (node.isGenerating()) {
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(imgContainer.adjusted(1, 1, -1, -1), 5.0, 5.0);
        p.setClipPath(clip);
        p.fillRect(imgContainer, UI::Theme::color(15, 23, 42, 210));
        const double radius = std::min(18., std::min(imgContainer.width(), imgContainer.height()) * .15);
        p.setFont(makeNodeFont(12.0f, QFont::DemiBold));
        p.setPen(UI::Theme::color(220, 235, 248));
        p.drawText(QRectF(imgContainer.left() + 16, imgContainer.center().y() + radius * 1.25 + 10, imgContainer.width() - 32, 40),
                   Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, UI::I18n::text(QString::fromUtf8("Генерация изображения")));
        p.restore();
    }

    p.setFont(makeNodeFont(8.5f,QFont::DemiBold));p.setPen(UI::Theme::color(195,218,241));
    const auto references=QJsonDocument::fromJson(QByteArray::fromStdString(node.getProperty("output_visible_references","[]"))).array();
    const auto library=layout.promptLibrary();button(library,"",33);
    p.save();p.setPen(QPen(UI::Theme::icon(QColor(195,218,241),true),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
    const auto book=QPointF(library.left()+14,library.center().y());
    QPainterPath pages;pages.moveTo(book+QPointF(0,-5));pages.lineTo(book+QPointF(-6,-6));pages.lineTo(book+QPointF(-6,5));pages.lineTo(book+QPointF(0,6));
    pages.lineTo(book+QPointF(6,5));pages.lineTo(book+QPointF(6,-6));pages.lineTo(book+QPointF(0,-5));pages.lineTo(book+QPointF(0,6));p.drawPath(pages);
    p.setFont(makeNodeFont(layout.scale<.85?7.5f:9.f,QFont::DemiBold));
    p.drawText(library.adjusted(29,0,-24,0),Qt::AlignVCenter, UI::I18n::text("Prompt Library"));
    const auto arrow=QPointF(library.right()-12,library.center().y());p.drawLine(arrow+QPointF(-3,-1),arrow+QPointF(0,2));p.drawLine(arrow+QPointF(0,2),arrow+QPointF(3,-1));
    p.restore();
    for(int i=0;i<3;++i) {
        const auto rect=layout.promptAction(i);button(rect,"",30+i);const auto center=rect.center();
        if(i<2)drawHeaderIcon(p,float(center.x()),float(center.y()),i==0?7:5,UI::Theme::color(195,218,241));
        else {
            p.save();p.translate(center);p.rotate(-40);p.setBrush(Qt::NoBrush);
            p.setPen(QPen(UI::Theme::icon(QColor(195,218,241),true),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.drawRoundedRect(QRectF(-8,-3,10,6),3,3);p.drawRoundedRect(QRectF(-2,-3,10,6),3,3);
            p.restore();
        }
    }
    if(!references.isEmpty()) {
        const auto strip=layout.imageRect().adjusted(6,layout.imageRect().height()-36,-6,-4);
        p.fillRect(strip,UI::Theme::color(15,23,42,225));int x=int(strip.x());
        for(int i=0;i<std::min(6,int(references.size()));++i) {
            const auto path=references[i].toString();
            const auto thumbnail=Services::PreviewImageCache::instance().get(path,60).scaled(30,30,Qt::KeepAspectRatio,Qt::SmoothTransformation);
            p.drawImage(QRectF(x,strip.y(),30,30),thumbnail);x+=34;
        }
        p.setPen(UI::Theme::color(190,215,240));p.setFont(makeNodeFont(7.f));
        p.drawText(QRectF(x+4,strip.y(),strip.right()-x-4,30),Qt::AlignVCenter, UI::I18n::text(QString("References · %1").arg(references.size())));
    }
    // 2. Prompt Text Area Box
    renderNodeTextField(p, node, "content", textController);

    const auto model=QString::fromStdString(node.getModel());QString modelLabel=model;
    for(const auto& entry:Services::Models::images())if(entry.id==model)modelLabel=entry.label;
    if(layout.comfy)modelLabel="Configure ComfyUI workflow  ›";
    button(layout.modelRect(),"",0);
    const auto modelRect=layout.modelRect();p.setFont(makeNodeFont(layout.scale<.85?9.f:12.f,QFont::DemiBold));p.setPen(UI::Theme::color(222,238,255));
    p.drawText(modelRect.adjusted(14,5,-30,-modelRect.height()/2),Qt::AlignLeft|Qt::AlignVCenter, UI::I18n::text(p.fontMetrics().elidedText(modelLabel,Qt::ElideRight,int(modelRect.width()-44))));
    p.setFont(makeNodeFont(7.5f));p.setPen(UI::Theme::color(139,167,195));
    p.drawText(modelRect.adjusted(14,modelRect.height()/2,-30,-3),Qt::AlignLeft|Qt::AlignVCenter, UI::I18n::text(p.fontMetrics().elidedText(layout.comfy?QString("Workflow and input bindings"):model,Qt::ElideRight,int(modelRect.width()-44))));
    p.setPen(UI::Theme::color(80,210,245));p.drawText(modelRect.adjusted(modelRect.width()-26,0,-8,0),Qt::AlignCenter, UI::I18n::text("›"));
    if(!layout.comfy)for(bool resolution:{false,true}) {
        const auto rect=resolution?layout.resolutionRect():layout.ratioRect();panel(rect);
        const auto current=QString::fromStdString(resolution?node.getResolution():node.getAspectRatio());
        p.setFont(makeNodeFont(layout.scale<.85?7.f:9.f,QFont::DemiBold));p.setPen(UI::Theme::color(167,190,218));
        p.drawText(QRectF(rect.x()+12,rect.y()+5*layout.scale,rect.width()-54,30*layout.scale),Qt::AlignLeft|Qt::AlignVCenter, UI::I18n::text((resolution?QString("Resolution · "):QString("Aspect Ratio · "))+current));
        button(layout.more(resolution),"···",resolution?2:1);
        const auto choices=resolution?layout.resolutionChoices:layout.ratioChoices;
        const auto supported=resolution?Services::Models::resolutions(model):Services::Models::ratios(model);
        for(int i=0;i<std::min(4,int(choices.size()));++i)button(layout.quick(resolution,i),choices[i],(resolution?20:10)+i,current==choices[i],supported.contains(choices[i]));
    }
    auto toggle=[&](QRectF rect,QString title,QString subtitle,int id,bool on) {
        panel(rect);if(node.getHoveredEditorControl()==id){p.setBrush(UI::Theme::color(26,49,66));p.drawRoundedRect(rect,9,9);}
        const float trackW=44*layout.scale,trackH=24*layout.scale;
        p.setFont(makeNodeFont(layout.scale<.85?7.f:9.f,QFont::DemiBold));p.setPen(UI::Theme::color(217,231,249));
        p.drawText(QRectF(rect.x()+12,rect.y()+4,rect.width()-trackW-28,24*layout.scale),Qt::AlignLeft|Qt::AlignVCenter, UI::I18n::text(title));
        p.setFont(makeNodeFont(layout.scale<.85?6.5f:7.5f));p.setPen(UI::Theme::color(130,153,180));
        p.drawText(rect.adjusted(12,32*layout.scale,-12,-4),Qt::AlignLeft|Qt::AlignVCenter, UI::I18n::text(p.fontMetrics().elidedText(subtitle,Qt::ElideRight,int(rect.width()-24))));
        const float prog = ToggleAnimationManager::instance().progress(node.getId(), id, on);
        QRectF track(rect.right()-trackW-12,rect.y()+8*layout.scale,trackW,trackH);
        p.setPen(Qt::NoPen);
        const QColor onColor = id == 4 ? UI::Theme::emerald() : UI::Theme::violet(); // Batch emerald, others violet
        const int r = static_cast<int>(53 + (onColor.red() - 53) * prog);
        const int g = static_cast<int>(69 + (onColor.green() - 69) * prog);
        const int b = static_cast<int>(91 + (onColor.blue() - 91) * prog);
        p.setBrush(QColor(r, g, b));
        p.drawRoundedRect(track,trackH/2,trackH/2);
        p.setBrush(UI::Theme::color(231,241,253));
        const float thumbX = track.x() + (3.0f + prog * 20.0f) * layout.scale;
        p.drawEllipse(QRectF(thumbX,track.y()+3*layout.scale,18*layout.scale,18*layout.scale));
    };
    toggle(layout.downloadRect(),"Auto Download","Save generated images",3,node.isAutoDownload());
    if(!layout.comfy)toggle(layout.batchRect(),"Batch Mode",node.isBatchApiMode()?"Delayed · −50% cost":"Immediate generation",4,node.isBatchApiMode());
    {   // Batch API mode: the Generate button turns emerald and says "(Batch)"
        const bool batchRun=!layout.comfy&&node.isBatchApiMode();
        const QString runLabel=node.isGenerating()?"Cancel Generation":batchRun?"Generate Image (Batch)":"Generate Image";
        if(batchRun) {
            const bool hover=node.getHoveredEditorControl()==6;
            p.setPen(Qt::NoPen);p.setBrush(hover?UI::Theme::emerald().darker(118):UI::Theme::emerald());p.drawRoundedRect(layout.runRect(),8,8);
            p.setPen(UI::Theme::color(236,255,250));p.setFont(makeNodeFont(layout.scale<.85?7.5f:9.f,QFont::DemiBold));
            p.drawText(layout.runRect().adjusted(3,0,-3,0),Qt::AlignCenter,UI::I18n::text(runLabel));
        } else button(layout.runRect(),runLabel,6,true);
    }
    button(layout.chainRect(),"",7);
    const auto centre=layout.chainRect().center();p.setPen(QPen(UI::Theme::color(100,225,249),1.5));p.setBrush(Qt::NoBrush);p.drawEllipse(centre,10,10);
    QPainterPath play;play.moveTo(centre+QPointF(-3,-5));play.lineTo(centre+QPointF(5,0));play.lineTo(centre+QPointF(-3,5));play.closeSubpath();p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(220,245,255));p.drawPath(play);

}

} // namespace Rendering::Nodes
