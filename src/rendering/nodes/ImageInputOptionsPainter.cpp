#include "canvas/ImageInputOutputSelection.h"
#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "app/VectorIcons.h"
#include <QFileInfo>
#include "ImageInputPaintSupport.h"
#include "canvas/CanvasTextController.h"
#include <QSvgRenderer>
namespace Rendering::Nodes {
void paintImageInputOptions(const ImageInputPaintContext &s) {
    auto &p = s.p;
    const auto &n = s.node;
    const auto &l = s.layout;
    auto paths = n.getBatchFiles();
    if (paths.empty() && !n.getImagePathA().empty())
        paths.push_back(n.getImagePathA());
    const auto divider = l.fullscreen ? QRectF(-100, -100, 0, 0) : l.previewSettingsDivider();
    const bool dividerHover =
        n.getHoveredEditorControl() == Canvas::ImageInputLayout::PreviewSettingsDivider;
    p.setPen(QPen(dividerHover ? UI::Theme::color(48, 201, 232) : UI::Theme::color(46, 71, 91),
                  dividerHover ? 2 : 1));
    p.drawLine(QPointF(divider.left(), divider.center().y()),
               QPointF(divider.right(), divider.center().y()));
    p.setPen(QPen(dividerHover ? UI::Theme::color(161, 237, 248) : UI::Theme::color(99, 139, 162), 1.5));
    const auto dividerCenter = divider.center();
    for (int offset : {-3, 0, 3})
        p.drawLine(QPointF(dividerCenter.x() - 13, dividerCenter.y() + offset),
                   QPointF(dividerCenter.x() + 13, dividerCenter.y() + offset));
    s.panel(l.sourcePanel(), UI::Theme::color(11, 19, 30));
    const UI::IconType icons[]={UI::IconType::LinkChain,UI::IconType::Plus,UI::IconType::Copy,UI::IconType::ClipboardPaste,UI::IconType::Trash,UI::IconType::WinClose};
    auto icon=[&](QRectF rect,UI::IconType type){auto svg=UI::VectorIcons::getSvgTemplate(type);svg.replace("COLOR",UI::Theme::primary().name());QSvgRenderer vector(svg.toUtf8());vector.render(&p,QRectF(rect.center()-QPointF(9,9),QSizeF(18,18)));};
    for(int i=0;i<int(Canvas::ImageInputLayout::sourceActionOrder.size());++i){s.button(l.sourceAction(i),{},Canvas::ImageInputLayout::sourceActionOrder[i]);icon(l.sourceAction(i),icons[i]);}
    p.setPen(UI::Theme::color(128, 203, 225));
    p.setFont(makeNodeFont(8, QFont::DemiBold));
    p.drawText(QRectF(l.sourcePanel().x() + 8, l.sourcePanel().y(), l.sourcePanel().width() - 68, 24), Qt::AlignVCenter, UI::I18n::text(QString("Input images · %1").arg(paths.size())));
    for(int i=0;i<2;++i){s.button(l.previewSizeButton(false,i),{},Canvas::ImageInputLayout::InputPreviewMinus+i);icon(l.previewSizeButton(false,i),i?UI::IconType::Plus:UI::IconType::Minus);}
    const int page = l.sourceOffset;
    auto thumbnail = [&](const QRectF &r, const std::string &path, int index, bool selected, int id) {
        const bool hover = n.getHoveredEditorControl() == id;
        p.setPen(QPen(selected ? UI::Theme::color(0, 197, 230)
                      : hover  ? UI::Theme::color(93, 160, 180)
                               : UI::Theme::color(35, 54, 71),
                      selected ? 2 : 1));
        p.setBrush(UI::Theme::color(18, 29, 43));
        p.drawRoundedRect(r, 5, 5);
        const auto image = Services::PreviewImageCache::instance().get(QString::fromStdString(path), 128);
        if (!image.isNull()) {
            auto size = image.size().scaled(r.adjusted(4, 4, -4, -18).size().toSize(), Qt::KeepAspectRatio);
            QRectF target(r.center().x() - size.width() / 2., r.y() + 4, size.width(), size.height());
            p.drawImage(target, image);
        }
        p.setPen(selected ? UI::Theme::color(115, 224, 240) : UI::Theme::color(164, 185, 202));
        p.setFont(makeNodeFont(6.5, QFont::DemiBold));
        p.drawText(r.adjusted(1, r.height() - 16, -1, 0), Qt::AlignCenter, UI::I18n::text(QString("#%1").arg(index + 1)));
    };
    p.save();
    p.setClipRect(l.gridViewport(false).adjusted(-2, 0, 2, 0)); // cut-off thumbnails stay visible, clipped
    for (int i = 0; i < l.drawnSources() && page + i < int(paths.size()); ++i)
    {
        thumbnail(l.sourceThumb(i), paths[page + i], page + i, page + i == n.getSelectedBatchIndex(),
                  Canvas::ImageInputLayout::SourceBase + i);
        if(Canvas::ImageInputSources::linked(n,page+i)){
            const auto rect=l.sourceClose(i);
            p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(18,29,43));p.drawRoundedRect(rect,3,3);
            auto svg=UI::VectorIcons::getSvgTemplate(UI::IconType::LinkChain);svg.replace("COLOR",UI::Theme::primary().name());
            QSvgRenderer vector(svg.toUtf8());vector.render(&p,rect.adjusted(2,2,-2,-2));
        }else if(n.getHoveredEditorControl()==Canvas::ImageInputLayout::SourceBase+i){ // close shows only while the cursor is on the thumbnail
            const auto rect=l.sourceClose(i);
            const bool hover=n.getProperty("image_close_hover","-1")==std::to_string(page+i);
            const QColor red(239,68,68);
            p.setPen(hover?QPen(red,1):QPen(Qt::NoPen));
            p.setBrush(hover?QColor(153,27,27):UI::Theme::color(18,29,43));
            p.drawRoundedRect(rect,3,3);
            auto svg=UI::VectorIcons::getSvgTemplate(UI::IconType::WinClose);
            svg.replace("COLOR",hover?QString("#ffffff"):UI::Theme::color(164,185,202).name());
            QSvgRenderer vector(svg.toUtf8());vector.render(&p,rect.adjusted(3,3,-3,-3));
        }
    }
    const bool highlight=n.getProperty("input_area_hover","0")=="1"||n.getProperty("image_drop_hover","0")=="1";
    p.setBrush(Qt::NoBrush);p.setPen(QPen(highlight?UI::Theme::primary():UI::Theme::color(51,65,85),highlight?1.8:1.,Qt::DashLine));
    if(int(paths.size())-page>=0&&int(paths.size())-page<l.drawnSources()){
        p.drawRoundedRect(l.addTile(),5,5);icon(l.addTile(),UI::IconType::Plus);
    }
    p.restore();
    if (s.curMode == 4) {
        s.button(l.batchOption(0), "Individual", Canvas::ImageInputLayout::Individual,
                 n.isIndividualGridSettings());
        s.button(l.batchOption(1), "Apply to all", Canvas::ImageInputLayout::ApplyAll);
        s.button(l.batchOption(2), "Reset photo", Canvas::ImageInputLayout::ResetCurrent);
    }
    if (s.curMode == 0) {
        p.setPen(UI::Theme::color(139, 170, 190));
        p.drawText(l.toggleIncludeOriginal(), Qt::AlignVCenter, UI::I18n::text("Original images"));
    }
    // Native inline text controller renders this field and its selection/caret.
    const auto fields = Canvas::NodeLayout::getTextFields(n);
    for (const auto &field : fields)
        if (field.fieldKey == "asset_name") {
            if (s.context.textController)
                renderNodeTextField(p, n, "asset_name", s.context.textController);
            else {
                s.panel(field.bounds, UI::Theme::color(10, 18, 28));
                p.setPen(UI::Theme::color(208, 223, 239));
                p.drawText(field.innerRect(), Qt::AlignVCenter, QString::fromStdString(n.getAssetName()));
            }
        }
    const auto results = s.curMode == 0 ? paths : n.getGeneratedSlicePaths();
    const int resultPage = l.resultOffset;
    p.setPen(UI::Theme::color(139, 170, 190));
    p.setFont(makeNodeFont(7, QFont::Normal));
    p.drawText(QRectF(l.contentX + l.contentW * .81f, l.assetSetY, l.contentW * .19f, l.assetSetH),
               Qt::AlignCenter, UI::I18n::text(QString("%1 outputs").arg(results.size())));
    if (s.curMode != 0) {
        s.panel(l.resultPanel(), UI::Theme::color(11, 19, 30));
        p.setPen(UI::Theme::color(128, 203, 225));
        p.drawText(l.resultPanel().adjusted(8, 0, -62, 24 - l.resultPanel().height()), Qt::AlignVCenter, UI::I18n::text(QString("Output images · %1").arg(results.size())));
        for(int i=0;i<2;++i){s.button(l.previewSizeButton(true,i),{},Canvas::ImageInputLayout::OutputPreviewMinus+i);icon(l.previewSizeButton(true,i),i?UI::IconType::Plus:UI::IconType::Minus);}
        s.button(l.outputIncludeToggle(), n.isIncludeOriginal() ? "Original + processed" : "Processed only",
                 Canvas::ImageInputLayout::ToggleIncludeOrig, n.isIncludeOriginal());
        if (s.curMode == 4)
            s.button(l.processBatchOutput(), n.isGenerating() ? "Processing..." : "Process all",
                     Canvas::ImageInputLayout::ProcessBatchOutput, false, !n.isGenerating(),
                     UI::Theme::color(0, 142, 184));
        p.save();
        p.setClipRect(l.gridViewport(true).adjusted(-2, 0, 2, 0));
        for(const auto& header:l.resultHeaders) {
            const int visible=header.first-resultPage;
            if(visible<0||visible>=l.drawnResults())continue;
            auto rect=l.resultThumb(visible);rect.setWidth(l.gridViewport(true).width());rect.setHeight(20);
            p.setPen(UI::Theme::primary());p.setFont(makeNodeFont(7,QFont::DemiBold));
            p.drawText(rect,Qt::AlignVCenter,UI::I18n::text("Image %1").arg(header.second));
            p.setPen(UI::Theme::color(46,71,91));p.drawLine(rect.bottomLeft(),rect.bottomRight());
        }
        for (int i = 0; i < l.drawnResults() && resultPage + i < l.resultCount; ++i) {
            const int index=l.resultIndex(resultPage+i);
            if(index>=0 && index<int(results.size())){
                thumbnail(l.resultImageThumb(i), results[index], index, false,
                          Canvas::ImageInputLayout::ResultBase + i);
                {   // download / copy / detach while the cursor is on this thumbnail
                    const int hovered=n.getHoveredEditorControl(),actionBase=Canvas::ImageInputLayout::ResultActionBase+i*3;
                    if(hovered==Canvas::ImageInputLayout::ResultBase+i||(hovered>=actionBase&&hovered<actionBase+3)) {
                        p.save();p.setRenderHint(QPainter::Antialiasing,true);
                        p.setPen(QPen(UI::Theme::color(51,65,85,200),1.0));p.setBrush(UI::Theme::color(15,23,42,235));
                        p.drawRoundedRect(l.resultActionPill(i),6,6);
                        for(int k=0;k<3;++k) {
                            const auto rect=l.resultAction(i,k);const bool hot=hovered==actionBase+k;
                            if(hot){p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(56,189,248,70));p.drawRoundedRect(rect,4,4);}
                            p.setPen(QPen(hot?UI::Theme::color(255,255,255):UI::Theme::color(148,163,184),1.25,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
                            const float cx=float(rect.center().x()),cy=float(rect.center().y());
                            if(k==0) {
                                p.drawLine(QPointF(cx,cy-4.2),QPointF(cx,cy+1.8));p.drawLine(QPointF(cx-2.5,cy-0.7),QPointF(cx,cy+1.8));p.drawLine(QPointF(cx+2.5,cy-0.7),QPointF(cx,cy+1.8));
                                p.drawLine(QPointF(cx-4,cy+2),QPointF(cx-4,cy+4.5));p.drawLine(QPointF(cx-4,cy+4.5),QPointF(cx+4,cy+4.5));p.drawLine(QPointF(cx+4,cy+4.5),QPointF(cx+4,cy+2));
                            } else if(k==1) {
                                p.drawRoundedRect(QRectF(cx-3.8,cy-2.0,5.2,5.6),1.0,1.0);p.drawRoundedRect(QRectF(cx-1.4,cy-4.0,5.2,5.6),1.0,1.0);
                            } else {
                                p.drawLine(QPointF(cx-4,cy-1),QPointF(cx-4,cy+4));p.drawLine(QPointF(cx-4,cy+4),QPointF(cx+1,cy+4));
                                p.drawLine(QPointF(cx-0.5,cy+0.5),QPointF(cx+4,cy-4));p.drawLine(QPointF(cx+0.5,cy-4),QPointF(cx+4,cy-4));p.drawLine(QPointF(cx+4,cy-4),QPointF(cx+4,cy-0.5));
                            }
                        }
                        p.restore();
                    }
                }
                const bool checked=Canvas::ImageInputOutputSelection::enabled(n,results[index]);
                const auto check=l.resultCheckbox(i);
                p.setPen(QPen(UI::Theme::color(160,196,218),1));p.setBrush(checked?UI::Theme::primary():UI::Theme::color(15,23,37));p.drawRoundedRect(check,3,3);
                if(checked){p.setPen(QPen(UI::Theme::color(245,252,255),1.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));QPainterPath tick;tick.moveTo(check.left()+2.5,check.top()+6);tick.lineTo(check.left()+5,check.top()+8.5);tick.lineTo(check.right()-2,check.top()+3);p.drawPath(tick);}
            }
        }
        p.restore();
        if (results.empty()) {
            p.setPen(UI::Theme::color(120, 146, 169));
            p.drawText(l.gridViewport(true), Qt::AlignCenter | Qt::TextWordWrap, UI::I18n::text("Process to preview output assets"));
        }
    }
    for (bool result : {false, true}) {
        if (result && s.curMode == 0)
            continue;
        if ((result ? l.resultCount : l.sourceCount) <= (result ? l.visibleResults() : l.visibleSources()))
            continue;
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(25, 39, 54));
        p.drawRoundedRect(l.scrollTrack(result), 4, 4);
        p.setBrush(UI::Theme::color(67, 111, 133));
        p.drawRoundedRect(l.scrollThumb(result), 4, 4);
    }
    s.button(l.action(0), n.isGenerating() ? "Processing..." : "Process",
             Canvas::ImageInputLayout::ProcessImages, true);
    s.button(l.btnDownloadZip(), "Export ZIP", Canvas::ImageInputLayout::DownloadZip);
    const bool hasArchive=QFileInfo::exists(QString::fromStdString(n.getProperty("input_export_zip","")));
    s.button(l.btnZipFolder(),{},Canvas::ImageInputLayout::OpenZipFolder,false,hasArchive);
    UI::VectorIcons::get(UI::IconType::Folder,18,hasArchive?"#b8d2f0":"#53677d").paint(&p,l.btnZipFolder().adjusted(7,7,-7,-7).toRect());
    s.button(l.btnSendToNote(), {}, Canvas::ImageInputLayout::SendToNote);
    UI::VectorIcons::get(UI::IconType::Document,18,"#b8d2f0").paint(&p,l.btnSendToNote().adjusted(0,0,0,0).toRect().adjusted(int(l.btnSendToNote().width()/2)-9,int(l.btnSendToNote().height()/2)-9,-(int(l.btnSendToNote().width()/2)-9),-(int(l.btnSendToNote().height()/2)-9)));
    s.button(l.btnSendToCanvas(), {}, Canvas::ImageInputLayout::SendToCanvas);
    UI::VectorIcons::get(UI::IconType::Cube3D,18,"#b8d2f0").paint(&p,l.btnSendToCanvas().toRect().adjusted(int(l.btnSendToCanvas().width()/2)-9,int(l.btnSendToCanvas().height()/2)-9,-(int(l.btnSendToCanvas().width()/2)-9),-(int(l.btnSendToCanvas().height()/2)-9)));
}
} // namespace Rendering::Nodes
