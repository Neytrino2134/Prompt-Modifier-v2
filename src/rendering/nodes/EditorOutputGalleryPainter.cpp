#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "ImageEditorPaintSupport.h"
#include <QDateTime>
#include "canvas/EditorSelection.h"
namespace Rendering::Nodes {
void paintEditorOutputGallery(const ImageEditorPaintContext &state) {
    auto &p = state.p;
    const auto &node = state.node;
    const auto &layout = state.layout;
    const float rightX = state.rightX;
    const float rightW = state.rightW;
    const float toolY = state.contentY + 26.0f + 6.0f, toolH = 28.0f, botCtrlY = state.layout.controlsY;
    const auto &outImgs = state.node.getEditorOutputImages();
    const int totalFrames=Canvas::EditorCanvasPaging::outputCount(node);
    const auto placeholder=[&](const QRectF &cardRect,bool plural) {
                    const auto center=cardRect.center();
                    if(node.isGenerating()) {
                        // The spinner sprite is drawn on the GPU at the card centre; only the caption goes under it.
                        const double radius=std::min(18.,std::min(cardRect.width(),cardRect.height())*.15);
                        p.setFont(makeNodeFont(12.f,QFont::DemiBold));p.setPen(UI::Theme::color(220,235,248));
                        p.drawText(QRectF(cardRect.left()+16,center.y()+radius*1.25+10,cardRect.width()-32,40),Qt::AlignHCenter|Qt::AlignTop|Qt::TextWordWrap,
                                   UI::I18n::text(QString::fromUtf8("Генерация изображения")));
                        return;
                    }
                    p.save();p.translate(center+QPointF(0,-18));
                    const qreal scale=std::min({cardRect.width()/100.,cardRect.height()/100.,1.2});p.scale(scale,scale);
                    const QRectF picture(-25,-20,50,42);
                    p.setPen(QPen(UI::Theme::primary(),3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);p.drawRoundedRect(picture,3,3);
                    p.setPen(Qt::NoPen);p.setBrush(UI::Theme::primary());p.drawEllipse(QPointF(11.5,-7.4),5,5);
                    QPainterPath mountains;mountains.moveTo(-23,20);mountains.lineTo(-23,14);mountains.lineTo(-10,0);mountains.lineTo(3,12);mountains.lineTo(9,7);mountains.lineTo(23,19);mountains.lineTo(23,20);mountains.closeSubpath();p.drawPath(mountains);p.restore();
                    p.setFont(makeNodeFont(12.f,QFont::DemiBold));p.setPen(UI::Theme::color(220,235,248));
                    p.drawText(QRectF(cardRect.left()+16,center.y()+26,cardRect.width()-32,64),Qt::AlignHCenter|Qt::AlignTop|Qt::TextWordWrap,(plural?QString::fromUtf8("Изображения появятся здесь"):QString::fromUtf8("Изображение появится здесь")));
    };
    p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(15,21,32));
    p.drawRoundedRect(layout.outputViewport(),4,4);
    if(!layout.historyViewport().isEmpty()) {
        const auto view=layout.historyViewport(),divider=layout.historyDivider();
        p.setPen(QPen(UI::Theme::color(38,48,65),1));
        p.drawLine(QPointF(divider.left()+4,divider.center().y()),QPointF(divider.right()-4,divider.center().y()));
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(15,21,32));p.drawRoundedRect(view,4,4);
        p.save();p.setClipRect(view); // the window slides: everything is clipped to the animated height
        p.setBrush(UI::Theme::color(30,41,59));p.drawRoundedRect(QRectF(view.x(),view.y(),view.width(),26),4,4);
        const auto history=node.getEditorHistory();
        const auto selected=node.propertyLines("editor_history_sel");
        const QColor ice=UI::Theme::color(203,216,231);
        const UI::IconType icons[]={UI::IconType::Grid2x2,UI::IconType::WinClose,UI::IconType::ResetCanvasLoop,UI::IconType::Save,UI::IconType::ArchiveBox,UI::IconType::Document,UI::IconType::Image,UI::IconType::ClearCacheBroom,UI::IconType::Minus,UI::IconType::Plus,UI::IconType::Cube3D};
        const qreal contentFade=std::clamp(std::atof(node.getProperty("editor_history_f","1").c_str()),0.0,1.0); // buttons and thumbnails fade separately from the slide
        p.setOpacity(contentFade);
        using L=Canvas::ImageEditorLayout;
        for(int i=0;i<(layout.historyT>.3f?L::kHistoryButtons:0);++i) {
            const auto rect=layout.historyButton(i);
            p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(node.getHoveredEditorControl()==L::historyControlId(i)?QColor(40,57,75):QColor(27,39,55)));p.drawRoundedRect(rect,4,4);
            state.icon(QRectF(rect.center()-QPointF(6,6),QSizeF(12,12)),icons[i],ice);
        }
        // Dividers between the groups: selection | saving | into nodes | clear | thumbnail size.
        if(layout.historyT>.3f) {
            p.setPen(QPen(UI::Theme::color(71,85,105),1.0));
            for(int slot=1;slot<L::kHistoryButtons;++slot)if(L::historyGroupStart(slot)) {
                const float x=layout.historyGroupDividerX(slot);const auto r=layout.historyButtonAtSlot(slot);
                p.drawLine(QPointF(x,r.top()+4),QPointF(x,r.bottom()-4));
            }
        }
        p.setOpacity(1.0);
        {
            const auto rect=layout.historyToggle();const bool hiddenState=node.getProperty("editor_history_hidden","0")=="1";
            p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(node.getHoveredEditorControl()==120?QColor(40,57,75):QColor(27,39,55)));p.drawRoundedRect(rect,4,4);
            state.icon(QRectF(rect.center()-QPointF(6,6),QSizeF(12,12)),hiddenState?UI::IconType::ChevronUp:UI::IconType::ChevronDown,ice);
        }
        p.setFont(makeNodeFont(8.5f,QFont::Bold));p.setPen(ice);
        p.drawText(QRectF(view.x()+8,view.y(),std::max(20.,(layout.historyT>.3f?layout.historyButton(0):layout.historyToggle()).left()-view.x()-12),26),Qt::AlignVCenter|Qt::AlignLeft,
                   UI::I18n::text(QString::fromUtf8("История генерации"))+(history.empty()?QString():QString(" · %1/%2").arg(selected.size()).arg(history.size())));
        p.setOpacity(contentFade);
        if(history.empty()&&layout.historyCapacity()>0) {
            p.setFont(makeNodeFont(8.f));p.setPen(UI::Theme::color(71,85,105));
            p.drawText(QRectF(view.x()+8,view.y()+30,view.width()-16,view.height()-34),Qt::AlignCenter|Qt::TextWordWrap,
                       UI::I18n::text(QString::fromUtf8("Здесь сохраняются все изображения, сгенерированные в этой ноде")));
        }
        const int first=layout.historyFirst();
        for(int i=0;i<layout.historyVisible();++i) {
            const auto &path=history[history.size()-1-(first+i)]; // newest first
            const QRectF cell=layout.historyCell(i);
            const bool checked=std::find(selected.begin(),selected.end(),path)!=selected.end();
            const bool focused=Canvas::EditorSelection::historyHighlighted(node,history,int(history.size())-1-(first+i));
            p.setPen(QPen(focused?UI::Theme::color(56,189,248):UI::Theme::color(51,65,85),focused?1.8:1.0));p.setBrush(UI::Theme::color(9,14,22));p.drawRoundedRect(cell,4,4);
            const QImage img=QFile::exists(QString::fromStdString(path))?Services::PreviewImageCache::instance().getAsync(QString::fromStdString(path),std::max(128,int(cell.width()))):QImage();
            if(!img.isNull()) {
                p.save();QPainterPath clip;clip.addRoundedRect(cell.adjusted(1,1,-1,-1),3,3);p.setClipPath(clip);
                const QSizeF scaled=QSizeF(img.size()).scaled(cell.size(),Qt::KeepAspectRatio);
                p.drawImage(QRectF(cell.x()+(cell.width()-scaled.width())/2,cell.y()+(cell.height()-scaled.height())/2,scaled.width(),scaled.height()),img);
                p.restore();
            }
            const auto box=layout.historyCheckbox(i);
            p.setPen(QPen(UI::Theme::color(71,85,105),1.0));p.setBrush(checked?UI::Theme::color(2,132,199):UI::Theme::color(15,23,42,200));p.drawRoundedRect(box,2.5,2.5);
            if(checked) {
                p.setPen(QPen(Qt::white,1.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                p.drawLine(QPointF(box.left()+2.5,box.top()+6.5),QPointF(box.left()+5.5,box.top()+9.5));
                p.drawLine(QPointF(box.left()+5.5,box.top()+9.5),QPointF(box.left()+10.5,box.top()+3.5));
            }
            const int hovered=node.getHoveredEditorControl();
            if(hovered>=3000&&(hovered-3000)/4==i) { // action panel only while the cell is hovered
                const UI::IconType cellIcons[]={UI::IconType::WinClose,UI::IconType::Copy,UI::IconType::Image};
                p.setPen(QPen(UI::Theme::color(51,65,85,200),1.0));p.setBrush(UI::Theme::color(15,23,42,235));p.drawRoundedRect(layout.historyPanel(i),6,6);
                for(int k=0;k<3;++k) {
                    const auto rect=layout.historyCellButton(i,k);const bool on=hovered==3000+i*4+k;
                    if(on){p.setPen(Qt::NoPen);p.setBrush(k==0?UI::Theme::color(239,68,68,80):UI::Theme::color(56,189,248,70));p.drawRoundedRect(rect,4,4);}
                    const QRectF iconRect(rect.center()-QPointF(5.5,5.5),QSizeF(11,11));
                    state.icon(iconRect,cellIcons[k],on?(k==0?UI::Theme::color(248,113,113):QColor(Qt::white)):UI::Theme::color(148,163,184));
                }
            }
        }
        p.restore();
    }
    if(node.isSequenceMode() && totalFrames==0) {
        placeholder(layout.outputViewport(),true);return;
    }
    // 4. Output Cards Grid (Between Toolbar and Bottom Controls)
    float outGridY = float(layout.outputCard(0).y());
    float outGridH = botCtrlY - outGridY - 6.0f;

    int outCols = layout.galleryColumns(true);
    int outRows = layout.galleryRows(true);
    float outGap = layout.galleryGap();
    float cardW = float(layout.outputCard(0).width());
    float cardH = float(layout.outputCard(0).height());

    if(node.isSequenceMode())state.scrollBar(true);
    int selOutIdx = node.getEditorSelectedOutputIndex();

    for (int r = 0; r < outRows; ++r) {
        for (int c = 0; c < outCols; ++c) {
            int cardIdx = Canvas::EditorCanvasPaging::index(node, true, r * outCols + c);
            if (cardIdx >= totalFrames)
                continue;

            float cx = float(layout.outputCard(0).x()) + c * (cardW + outGap);
            float cy = outGridY + r * (cardH + outGap);
            QRectF cardRect(cx, cy, cardW, cardH);

            bool isCardChecked = node.isEditorOutputChecked(cardIdx);
            bool isCardSelected = Canvas::EditorSelection::highlighted(node,1,cardIdx);

            bool hasOutImg = (cardIdx < static_cast<int>(outImgs.size()) && !outImgs[cardIdx].empty() &&
                              QFile::exists(QString::fromStdString(outImgs[cardIdx])));
            // Fallback to outputImagePath for slot 0
            std::string outPath;
            bool sourcePreview=false;
            if(!hasOutImg&&node.isSequenceMode()) {
                const auto& sources=node.getEditorInputImages();
                const int source=Canvas::EditorCanvasPaging::sourceIndex(node,cardIdx);
                outPath=source>=0&&source<int(sources.size())?sources[source]:(source==0?node.getImagePathA():"");
                sourcePreview=!outPath.empty()&&QFile::exists(QString::fromStdString(outPath));
            }
            if (hasOutImg) {
                outPath = outImgs[cardIdx];
            } else if (!node.isSequenceMode() && cardIdx == 0 && !node.getOutputImagePath().empty() &&
                       QFile::exists(QString::fromStdString(node.getOutputImagePath()))) {
                outPath = node.getOutputImagePath();
                hasOutImg = true;
                sourcePreview=false;
            }

            p.setPen(QPen(isCardSelected ? UI::Theme::color(56, 189, 248)
                                         : (hasOutImg ? UI::Theme::color(51, 65, 85) : UI::Theme::color(38, 48, 65)),
                          isCardSelected ? 1.5 : 1.0));
            p.setBrush(UI::Theme::color(15, 21, 32));
            if(!node.isSequenceMode())p.setPen(Qt::NoPen);
            p.drawRoundedRect(cardRect, 5.0, 5.0);

            if (hasOutImg || sourcePreview) {
                QImage oimg = node.isSequenceMode()?Services::PreviewImageCache::instance().getAsync(QString::fromStdString(outPath),256):Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(outPath));
                if (!oimg.isNull()) {
                    p.save();
                    QPainterPath cc;
                    cc.addRoundedRect(cardRect.adjusted(1, 1, -1, -1), 4.0, 4.0);
                    p.setClipPath(cc);
                    QSizeF scaled = QSizeF(oimg.size()).scaled(cardRect.size(), Qt::KeepAspectRatio);
                    QRectF otr(cardRect.x() + (cardRect.width() - scaled.width()) * 0.5f,
                               cardRect.y() + (cardRect.height() - scaled.height()) * 0.5f, scaled.width(),
                               scaled.height());
                    if(node.isSequenceMode())p.drawImage(otr,oimg);
                    else drawOriginalImagePreview(state.context,oimg,QString::fromStdString(outPath),cardRect);
                    if(sourcePreview)p.fillRect(cardRect,QColor(0,0,0,135));
                    p.restore();
                }
            } else {
                // Empty placeholder
                p.setFont(makeNodeFont(7.5f));
                p.setPen(UI::Theme::color(71, 85, 105));
                if(node.isSequenceMode())p.drawText(cardRect, Qt::AlignCenter, UI::I18n::text("Frame empty"));
                else{
                    placeholder(cardRect,false);
                }
            }

            // Card Checkbox at top-left
            if(node.isSequenceMode()){
            QRectF cChk(cx + 4.0f, cy + 4.0f, 13.0f, 13.0f);
            p.setPen(QPen(UI::Theme::color(71, 85, 105), 1.0));
            p.setBrush(isCardChecked ? UI::Theme::color(2, 132, 199) : UI::Theme::color(15, 23, 42, 200));
            p.drawRoundedRect(cChk, 2.5, 2.5);
            if (isCardChecked) {
                p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawLine(QPointF(cChk.left() + 2.5, cChk.top() + 6.5),
                           QPointF(cChk.left() + 5.5, cChk.top() + 9.5));
                p.drawLine(QPointF(cChk.left() + 5.5, cChk.top() + 9.5),
                           QPointF(cChk.left() + 10.5, cChk.top() + 3.5));
            }

            // Card Index Badge at bottom-right
            QRectF bBadge(cardRect.right() - 22.0f, cardRect.bottom() - 16.0f, 18.0f, 12.0f);
            p.setPen(Qt::NoPen);
            p.setBrush(UI::Theme::color(15, 23, 42, 200));
            p.drawRoundedRect(bBadge, 2.0, 2.0);
            p.setFont(makeNodeFont(6.5f, QFont::Bold));
            p.setPen(UI::Theme::color(203, 213, 225));
            p.drawText(bBadge, Qt::AlignCenter, UI::I18n::text(QString::number(cardIdx + 1)));
            }
            if(node.isGenerating()){
                p.save();p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(9,17,29,170));p.drawRoundedRect(cardRect.adjusted(1,1,-1,-1),4,4);
                p.restore(); // The spinner is a separate cached GPU sprite.
            }
            const auto frameState =
                QString::fromStdString(node.getProperty("frame_status_" + std::to_string(cardIdx), ""));
            if (node.isSequenceMode() && !frameState.isEmpty()) {
                QRectF status(cardRect.left() + 2, cardRect.bottom() - 16, cardRect.width() - 26, 14);
                p.setPen(Qt::NoPen);
                p.setBrush(UI::Theme::color(15, 23, 42, 220));
                p.drawRoundedRect(status, 2, 2);
                p.setPen(frameState == "failed" ? UI::Theme::color(248, 113, 113)
                         : frameState == "done" ? UI::Theme::color(52, 211, 153)
                                                : UI::Theme::color(250, 204, 21));
                p.drawText(status, Qt::AlignCenter, UI::I18n::text(frameState));
            }
        }
    }
    if(!node.isSequenceMode() && !node.isGenerating() && node.isImageAreaHovered())
        drawImageActionBar(p,layout.outputCard(0),node.getHoveredImageActionBtn());
}
} // namespace Rendering::Nodes









