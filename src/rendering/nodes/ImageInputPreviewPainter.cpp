#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "app/VectorIcons.h"
#include <QSvgRenderer>
#include "ImageInputPaintSupport.h"
#include "canvas/ImageInputPreviewGeometry.h"
#include "canvas/ImageInputSliceGeometry.h"
namespace Rendering::Nodes {
void paintImageInputPreview(const ImageInputPaintContext &state) {
    const auto &context = state.context;
    auto &p = state.p;
    const auto &node = state.node;
    const auto &layout = state.layout;
    const int curMode = layout.effectiveMode;
    const int rows = state.rows;
    const int cols = state.cols;
    // ==========================================
    // 2. DROP ZONE / IMAGE PREVIEW AREA
    // ==========================================
    QRectF dropZone = layout.dropZone();
    std::string imgPath = node.getImagePathA();
    bool hasImage = (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath)));

    if (!hasImage) {
        // Dashed border placeholder container matching mockup
        const bool hovered=node.getHoveredEditorControl()==Canvas::ImageInputLayout::BrowseBtn;
        p.setPen(QPen(hovered?UI::Theme::primary():UI::Theme::color(51, 65, 85), hovered?2.:1.5, Qt::DashLine));
        p.setBrush(UI::Theme::color(15, 23, 42, 140));
        p.drawRoundedRect(dropZone, 8.0, 8.0);

        // Center Icon & Text
        QPointF dzCenter = dropZone.center();
        float phIconY = dzCenter.y() - 36.0f * layout.scale;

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

        p.setFont(makeNodeFont(9.0f * layout.scale, QFont::DemiBold));
        p.setPen(UI::Theme::color(226, 232, 240));
        p.drawText(
            QRectF(dropZone.left(), phIconY + 18.0f * layout.scale, dropZone.width(), 20.0f * layout.scale),
            Qt::AlignCenter, UI::I18n::text("Drop image here"));

        p.setFont(makeNodeFont(7.5f * layout.scale, QFont::Normal));
        p.setPen(UI::Theme::color(148, 163, 184));
        p.drawText(
            QRectF(dropZone.left(), phIconY + 36.0f * layout.scale, dropZone.width(), 16.0f * layout.scale),
            Qt::AlignCenter, UI::I18n::text("or click to browse"));

        // Subtitle formats
        p.setFont(makeNodeFont(6.8f * layout.scale, QFont::Normal));
        p.setPen(UI::Theme::color(100, 116, 139));
        p.drawText(QRectF(dropZone.left(), phIconY + 62.0f * layout.scale, dropZone.width(), 16.0f),
                   Qt::AlignCenter, UI::I18n::text("Drop files or paste an image"));
    } else {
        // Draw Actual Image & Crop/Frame/Grid overlays
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(11, 16, 26));
        p.drawRoundedRect(dropZone, 8.0, 8.0);

        QImage imgFile = Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(imgPath));
        if (!imgFile.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(dropZone.adjusted(2, 2, -2, -2), 6.0, 6.0);
            p.setClipPath(clip);

            const QRectF tr = drawOriginalImagePreview(context, imgFile, QString::fromStdString(imgPath),
                                                       layout.imageViewport());

            // Overlays based on active mode
            if (curMode == 2) {
                // Multiple Frames Overlay
                auto frameItems = node.getFrameItems();
                int selIdx = node.getSelectedFrameIndex();
                for (size_t i = 0; i < frameItems.size(); ++i) {
                    const auto &fi = frameItems[i];
                    QRectF fr = fi.rect;
                    float fx = tr.x() + fr.x() * tr.width();
                    float fy = tr.y() + fr.y() * tr.height();
                    float fw = fr.width() * tr.width();
                    float fh = fr.height() * tr.height();
                    QRectF fRect(fx, fy, fw, fh);
                    bool isSel = (static_cast<int>(i) == selIdx);

                    if (!fi.polygon.empty()) { // N-gon crop: outline, numbered badge and (selected) draggable points
                        QPolygonF poly;
                        for (const auto &pt : fi.polygon)
                            poly << QPointF(tr.x() + pt.x() * tr.width(), tr.y() + pt.y() * tr.height());
                        p.setPen(QPen(isSel ? UI::Theme::color(0, 229, 255) : UI::Theme::color(148, 163, 184, 200), isSel ? 2.0 : 1.2));
                        p.setBrush(isSel ? QBrush(UI::Theme::color(0, 229, 255, 22)) : QBrush(Qt::NoBrush));
                        p.drawPolygon(poly);
                        if (isSel) {
                            p.setPen(QPen(UI::Theme::color(15, 23, 42), 1.2));
                            p.setBrush(UI::Theme::color(255, 255, 255));
                            for (const auto &pt : poly)
                                p.drawEllipse(pt, 4.5, 4.5);
                        }
                        const QString polyBadge = QString("#%1").arg(i + 1);
                        p.setFont(makeNodeFont(6.8f, QFont::Bold));
                        const int pw = QFontMetrics(p.font()).horizontalAdvance(polyBadge) + 8;
                        const QRectF pb(poly.boundingRect().left() + 3, poly.boundingRect().top() + 3, pw, 14);
                        p.setPen(Qt::NoPen);
                        p.setBrush(isSel ? UI::Theme::color(0, 229, 255) : UI::Theme::color(30, 41, 59, 220));
                        p.drawRoundedRect(pb, 2.5, 2.5);
                        p.setPen(isSel ? UI::Theme::color(15, 23, 42) : UI::Theme::color(241, 245, 249));
                        p.drawText(pb, Qt::AlignCenter, polyBadge);
                        continue;
                    }
                    p.setPen(
                        QPen(isSel ? UI::Theme::color(0, 229, 255) : UI::Theme::color(148, 163, 184, 200), isSel ? 2.0 : 1.2));
                    p.setBrush(Qt::NoBrush);
                    p.drawRect(fRect);

                    int fiCols = std::clamp(fi.cols, 1, 20);
                    int fiRows = std::clamp(fi.rows, 1, 20);
                    if (fiCols > 1 || fiRows > 1) {
                        p.setPen(QPen(isSel ? UI::Theme::color(0, 229, 255, 160) : UI::Theme::color(148, 163, 184, 120), 1.0,
                                      Qt::DashLine));
                        const auto colCuts=Canvas::ImageInputPreviewGeometry::cuts(fiCols,fi.colDividers);
                        const auto rowCuts=Canvas::ImageInputPreviewGeometry::cuts(fiRows,fi.rowDividers);
                        for (int c = 1; c < fiCols; ++c) {
                            float divX = fx + float(colCuts[c-1]) * fw;
                            p.drawLine(QPointF(divX, fy), QPointF(divX, fy + fh));
                        }
                        for (int r = 1; r < fiRows; ++r) {
                            float divY = fy + float(rowCuts[r-1]) * fh;
                            p.drawLine(QPointF(fx, divY), QPointF(fx + fw, divY));
                        }
                    }

                    if (isSel) {
                        float cornerLen = 8.0f;
                        p.setPen(QPen(UI::Theme::color(255, 255, 255), 2.2, Qt::SolidLine, Qt::SquareCap));
                        p.drawLine(QPointF(fx, fy), QPointF(fx + cornerLen, fy));
                        p.drawLine(QPointF(fx, fy), QPointF(fx, fy + cornerLen));
                        p.drawLine(QPointF(fx + fw, fy), QPointF(fx + fw - cornerLen, fy));
                        p.drawLine(QPointF(fx + fw, fy), QPointF(fx + fw, fy + cornerLen));
                        p.drawLine(QPointF(fx, fy + fh), QPointF(fx + cornerLen, fy + fh));
                        p.drawLine(QPointF(fx, fy + fh), QPointF(fx, fy + fh - cornerLen));
                        p.drawLine(QPointF(fx + fw, fy + fh), QPointF(fx + fw - cornerLen, fy + fh));
                        p.drawLine(QPointF(fx + fw, fy + fh), QPointF(fx + fw, fy + fh - cornerLen));
                    }

                    QString badgeTxt = (fiCols > 1 || fiRows > 1)
                                           ? QString("#%1 (%2×%3)").arg(i + 1).arg(fiCols).arg(fiRows)
                                           : QString("#%1").arg(i + 1);
                    p.setFont(makeNodeFont(6.8f, QFont::Bold));
                    QFontMetrics fmB(p.font());
                    int bW = fmB.horizontalAdvance(badgeTxt) + 8;
                    QRectF badge(fx + 3, isSel?fy+fh-17:fy+3, bW, 14);
                    p.setPen(Qt::NoPen);
                    p.setBrush(isSel ? UI::Theme::color(0, 229, 255) : UI::Theme::color(30, 41, 59, 220));
                    p.drawRoundedRect(badge, 2.5, 2.5);
                    p.setPen(isSel ? UI::Theme::color(15, 23, 42) : UI::Theme::color(241, 245, 249));
                    p.drawText(badge, Qt::AlignCenter, UI::I18n::text(badgeTxt));
                }
                {   // N-gon under construction: points, polyline and the finishing check mark
                    const auto draft = node.getPolygonDraft();
                    if (!draft.empty()) {
                        QPolygonF line;
                        for (const auto &pt : draft)
                            line << QPointF(tr.x() + pt.x() * tr.width(), tr.y() + pt.y() * tr.height());
                        p.setBrush(Qt::NoBrush);
                        p.setPen(QPen(UI::Theme::color(255, 206, 111), 1.8, Qt::DashLine));
                        p.drawPolyline(line);
                        if (line.size() >= 3) {
                            p.setPen(QPen(UI::Theme::color(255, 206, 111, 110), 1.2, Qt::DotLine));
                            p.drawLine(line.last(), line.first());
                        }
                        p.setPen(QPen(UI::Theme::color(15, 23, 42), 1.2));
                        for (int i = 0; i < line.size(); ++i) {
                            p.setBrush(i == 0 ? UI::Theme::color(0, 229, 255) : UI::Theme::color(255, 206, 111));
                            p.drawEllipse(line[i], i == 0 ? 6.0 : 4.5, i == 0 ? 6.0 : 4.5);
                        }
                        if (draft.size() >= 3) {
                            const Canvas::ImageInputPreviewGeometry preview(node, imgFile.size());
                            const auto rect = preview.polyFinishRect(draft);
                            state.button(rect, {}, 310);
                            const bool hot = node.getHoveredEditorControl() == 310;
                            p.setPen(Qt::NoPen);
                            p.setBrush(hot ? UI::Theme::color(0, 200, 140) : UI::Theme::color(0, 126, 174));
                            p.drawRoundedRect(rect, 6, 6);
                            p.setPen(QPen(Qt::white, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                            const auto c = rect.center();
                            p.drawPolyline(QPolygonF({c + QPointF(-6, 0), c + QPointF(-2, 5), c + QPointF(6, -5)}));
                        }
                    }
                }
                if(selIdx>=0 && selIdx<int(frameItems.size())) {
                    const Canvas::ImageInputPreviewGeometry preview(node,imgFile.size());
                    const int toolCount = frameItems[selIdx].polygon.empty() ? 6 : 2;
                    for(int i=0;i<toolCount;++i) {
                        const auto rect=preview.frameTool(frameItems[selIdx].rect,i,toolCount);
                        state.button(rect,{},300+i);
                        p.setPen(QPen(i==0 && node.getHoveredEditorControl()==300?QColor("#ef4444"):UI::Theme::primary(),1.6,Qt::SolidLine,Qt::RoundCap));
                        const auto center=rect.center();
                        if(i==0) {
                            p.drawLine(center+QPointF(-4,-4),center+QPointF(4,4));
                            p.drawLine(center+QPointF(-4,4),center+QPointF(4,-4));
                        } else if(i==toolCount-1) { // copy the cropped image
                            p.setPen(QPen(node.getHoveredEditorControl()==300+i?QColor(Qt::white):UI::Theme::primary(),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                            p.drawRoundedRect(QRectF(center.x()-5,center.y()-3,7,8),1.4,1.4);
                            p.drawRoundedRect(QRectF(center.x()-2,center.y()-6,7,8),1.4,1.4);
                        } else {
                            const auto sign=center+QPointF(-4,0);
                            p.drawLine(sign+QPointF(-3,0),sign+QPointF(3,0));
                            if(i%2==0)p.drawLine(sign+QPointF(0,-3),sign+QPointF(0,3));
                            p.setFont(makeNodeFont(6.5f,QFont::Bold));
                            p.drawText(rect.adjusted(12,0,0,0),Qt::AlignCenter, UI::I18n::text(i<=2?"X":"Y"));
                        }
                    }
                }
            } else if (curMode == 3 || curMode == 1) {
                // Multiple Grid or Single Crop Overlay
                float cx = tr.x() + node.getCropX() * tr.width();
                float cy = tr.y() + node.getCropY() * tr.height();
                float cw = node.getCropW() * tr.width();
                float ch = node.getCropH() * tr.height();
                QRectF overRect(cx, cy, cw, ch);

                p.setPen(QPen(UI::Theme::color(0, 210, 255), 1.8));
                p.setBrush(Qt::NoBrush);
                p.drawRect(overRect);

                // 4 Corner brackets
                float cornerLen = 10.0f;
                p.setPen(QPen(UI::Theme::color(255, 255, 255), 2.5, Qt::SolidLine, Qt::SquareCap));
                p.drawLine(QPointF(cx, cy), QPointF(cx + cornerLen, cy));
                p.drawLine(QPointF(cx, cy), QPointF(cx, cy + cornerLen));
                p.drawLine(QPointF(cx + cw, cy), QPointF(cx + cw - cornerLen, cy));
                p.drawLine(QPointF(cx + cw, cy), QPointF(cx + cw, cy + cornerLen));
                p.drawLine(QPointF(cx, cy + ch), QPointF(cx + cornerLen, cy + ch));
                p.drawLine(QPointF(cx, cy + ch), QPointF(cx, cy + ch - cornerLen));
                p.drawLine(QPointF(cx + cw, cy + ch), QPointF(cx + cw - cornerLen, cy + ch));
                p.drawLine(QPointF(cx + cw, cy + ch), QPointF(cx + cw, cy + ch - cornerLen));

                // 4 Edge handles
                p.setPen(Qt::NoPen);
                p.setBrush(UI::Theme::color(255, 255, 255));
                p.drawRoundedRect(QRectF(cx + cw * 0.5f - 6.0f, cy - 2.5f, 12.0f, 5.0f), 2.0, 2.0);
                p.drawRoundedRect(QRectF(cx + cw * 0.5f - 6.0f, cy + ch - 2.5f, 12.0f, 5.0f), 2.0, 2.0);
                p.drawRoundedRect(QRectF(cx - 2.5f, cy + ch * 0.5f - 6.0f, 5.0f, 12.0f), 2.0, 2.0);
                p.drawRoundedRect(QRectF(cx + cw - 2.5f, cy + ch * 0.5f - 6.0f, 5.0f, 12.0f), 2.0, 2.0);

                // Grid dividers and numbered cell badges if in Multiple Grid mode
                if (curMode == 3) {
                    const auto cells = node.computeGridSliceRects();
                    int cellIdx = 1;
                    const auto selCells = node.getSelectedGridCells();
                    bool hasCellFilter = !selCells.empty();

                    for (const auto &[cell, label] : cells) {
                        Q_UNUSED(label);
                        bool isCellSelected = !hasCellFilter || node.isGridCellSelected(cellIdx - 1);
                        const QRectF rawCell(tr.x() + cell.x() * tr.width(),
                                                tr.y() + cell.y() * tr.height(), cell.width() * tr.width(),
                                                cell.height() * tr.height());
                        const auto pixels=Canvas::gridSlicePixels(node,cell,imgFile.size());
                        if(pixels.isEmpty())continue;
                        const QRectF screenCell(tr.x()+double(pixels.x())/imgFile.width()*tr.width(),
                            tr.y()+double(pixels.y())/imgFile.height()*tr.height(),
                            double(pixels.width())/imgFile.width()*tr.width(),double(pixels.height())/imgFile.height()*tr.height());
                        if(node.isBorderThicknessEnabled()) {
                            QPainterPath gap;gap.setFillRule(Qt::OddEvenFill);gap.addRect(rawCell);gap.addRect(screenCell);
                            p.fillPath(gap,UI::Theme::color(8,14,24,210));
                        }

                        if (isCellSelected) {
                            p.setBrush(Qt::NoBrush);
                            p.setPen(QPen(UI::Theme::color(0, 210, 255, 220), 1.2));
                            p.drawRect(screenCell);

                            QRectF badge(screenCell.left() + 4, screenCell.top() + 4, 22, 14);
                            p.setPen(Qt::NoPen);
                            p.setBrush(UI::Theme::color(0, 229, 255));
                            p.drawRoundedRect(badge, 2.5, 2.5);
                            p.setFont(makeNodeFont(6.8f, QFont::Bold));
                            p.setPen(UI::Theme::color(15, 23, 42));
                            p.drawText(badge, Qt::AlignCenter, UI::I18n::text(QString("#%1").arg(cellIdx)));
                        } else {
                            p.setBrush(UI::Theme::color(15, 23, 42, 130));
                            p.setPen(QPen(UI::Theme::color(71, 85, 105, 140), 1.0, Qt::DotLine));
                            p.drawRect(screenCell);

                            QRectF badge(screenCell.left() + 4, screenCell.top() + 4, 22, 14);
                            p.setPen(Qt::NoPen);
                            p.setBrush(UI::Theme::color(30, 41, 59, 180));
                            p.drawRoundedRect(badge, 2.5, 2.5);
                            p.setFont(makeNodeFont(6.8f, QFont::Normal));
                            p.setPen(UI::Theme::color(148, 163, 184));
                            p.drawText(badge, Qt::AlignCenter, UI::I18n::text(QString("#%1").arg(cellIdx)));
                        }
                        cellIdx++;
                    }
                }
            }

            p.restore();

            // Resolution badge at bottom-left
            QString resText = QString("%1×%2 px").arg(imgFile.width()).arg(imgFile.height());
            p.setFont(makeNodeFont(7.2f, QFont::Bold));
            QFontMetrics fm(p.font());
            int badgeW = fm.horizontalAdvance(resText) + 12;
            int badgeH = 18;
            QRectF resBadge(dropZone.x() + 8, dropZone.bottom() - badgeH - 8, badgeW, badgeH);
            p.setPen(Qt::NoPen);
            p.setBrush(UI::Theme::color(15, 23, 42, 220));
            p.drawRoundedRect(resBadge, 4.0, 4.0);
            p.setPen(UI::Theme::color(226, 232, 240));
            p.drawText(resBadge, Qt::AlignCenter, UI::I18n::text(resText));
        }
    }
    {   // fullscreen editing toggle in the corner of the preview
        const auto rect=layout.fullscreenButton();
        state.button(rect,{},Canvas::ImageInputLayout::FullscreenToggle);
        p.save();p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(node.getHoveredEditorControl()==Canvas::ImageInputLayout::FullscreenToggle?QColor(Qt::white):UI::Theme::color(190,214,235),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const auto c=rect.center();const double s=layout.fullscreen?4.:7.,l=layout.fullscreen?4.:4.;
        const double dx[]{-1,1,1,-1},dy[]{-1,-1,1,1};
        for(int i=0;i<4;++i){
            const QPointF corner(c.x()+dx[i]*s,c.y()+dy[i]*s);
            p.drawPolyline(QPolygonF({corner-QPointF(dx[i]*l*(layout.fullscreen?-1:1),0),corner,corner-QPointF(0,dy[i]*l*(layout.fullscreen?-1:1))}));
        }
        p.restore();
    }
    if(hasImage){ // rotate -90 / +90
        for(bool right:{false,true}){
            const auto rect=layout.rotateButton(right);
            const int id=right?Canvas::ImageInputLayout::RotateRight:Canvas::ImageInputLayout::RotateLeft;
            state.button(rect,{},id);
            p.save();p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(node.getHoveredEditorControl()==id?QColor(Qt::white):UI::Theme::color(190,214,235),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            const auto c=rect.center();const double r=6.;
            // 270 degree arc with an arrow head at its open end
            p.drawArc(QRectF(c.x()-r,c.y()-r,2*r,2*r),90*16,right?-270*16:270*16);
            const QPointF tip(c.x(),c.y()-r);
            p.drawLine(tip,tip+QPointF(right?-3.5:3.5,-3.));
            p.drawLine(tip,tip+QPointF(right?-3.5:3.5,3.));
            p.restore();
        }
    }
    if(hasImage&&layout.sourceCount>1){
        for(bool next:{false,true}){
            const auto rect=layout.previewArrow(next);
            state.button(rect,{},next?Canvas::ImageInputLayout::PreviewNext:Canvas::ImageInputLayout::PreviewPrevious);
            auto svg=UI::VectorIcons::getSvgTemplate(next?UI::IconType::ChevronRight:UI::IconType::ChevronLeft);
            svg.replace("COLOR",UI::Theme::primary().name());
            QSvgRenderer renderer(svg.toUtf8());renderer.render(&p,rect.adjusted(5,9,-5,-9));
        }
    }
}
} // namespace Rendering::Nodes
