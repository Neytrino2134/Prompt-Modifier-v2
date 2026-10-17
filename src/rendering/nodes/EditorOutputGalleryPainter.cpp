#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "ImageEditorPaintSupport.h"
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
    // 4. Output Cards Grid (Between Toolbar and Bottom Controls)
    float outGridY = float(layout.outputCard(0).y());
    float outGridH = botCtrlY - outGridY - 6.0f;

    int outCols = layout.galleryColumns(true);
    int outRows = layout.galleryRows(true);
    float outGap = layout.galleryGap();
    float cardW = float(layout.outputCard(0).width());
    float cardH = float(layout.outputCard(0).height());

    state.scrollBar(true);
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
            bool isCardSelected = (cardIdx == selOutIdx);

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
            p.drawRoundedRect(cardRect, 5.0, 5.0);

            if (hasOutImg || sourcePreview) {
                QImage oimg = Services::PreviewImageCache::instance().getAsync(QString::fromStdString(outPath),256);
                if (!oimg.isNull()) {
                    p.save();
                    QPainterPath cc;
                    cc.addRoundedRect(cardRect.adjusted(1, 1, -1, -1), 4.0, 4.0);
                    p.setClipPath(cc);
                    QSizeF scaled = QSizeF(oimg.size()).scaled(cardRect.size(), Qt::KeepAspectRatio);
                    QRectF otr(cardRect.x() + (cardRect.width() - scaled.width()) * 0.5f,
                               cardRect.y() + (cardRect.height() - scaled.height()) * 0.5f, scaled.width(),
                               scaled.height());
                    p.drawImage(otr, oimg);
                    if(sourcePreview)p.fillRect(cardRect,QColor(0,0,0,135));
                    p.restore();
                }
            } else {
                // Empty placeholder
                p.setFont(makeNodeFont(7.5f));
                p.setPen(UI::Theme::color(71, 85, 105));
                p.drawText(cardRect, Qt::AlignCenter, UI::I18n::text("Frame empty"));
            }

            // Card Checkbox at top-left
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
            const auto frameState =
                QString::fromStdString(node.getProperty("frame_status_" + std::to_string(cardIdx), ""));
            if (!frameState.isEmpty()) {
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
}
} // namespace Rendering::Nodes
