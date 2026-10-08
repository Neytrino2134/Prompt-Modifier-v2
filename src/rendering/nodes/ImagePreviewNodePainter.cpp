#include "canvas/ImageOutputLayout.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include <QPainterPath>
#include <QFile>

namespace Rendering::Nodes {

void paintImageViewer(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;
    const float contentH = context.contentHeight;

    QRectF dropZone(10, contentY, contentW, contentH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(dropZone, 6.0, 6.0);

    std::string imgPath = node.getImagePathA();
    if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
        QImage imgFile(QString::fromStdString(imgPath));
        if (!imgFile.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(dropZone.adjusted(2, 2, -2, -2), 5.0, 5.0);
            p.setClipPath(clip);
            drawOriginalImagePreview(context,imgFile,QString::fromStdString(imgPath),dropZone);
            p.restore();

            // Resolution badge at bottom-left
            QString resText = QString("%1 × %2").arg(imgFile.width()).arg(imgFile.height());
            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            QFontMetrics fm(p.font());
            int badgeW = fm.horizontalAdvance(resText) + 12;
            int badgeH = 18;
            QRectF badgeRect(dropZone.x() + 8, dropZone.bottom() - badgeH - 8, badgeW, badgeH);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(15, 23, 42, 200));
            p.drawRoundedRect(badgeRect, 4.0, 4.0);
            p.setPen(QColor(148, 163, 184));
            p.drawText(badgeRect, Qt::AlignCenter, resText);

            // Gallery navigation pill at bottom-right
            auto gallery = node.getGallerySources();
            if (gallery.size() > 1) {
                float pillW = 86.0f;
                float pillH = 20.0f;
                QRectF gPill(dropZone.right() - pillW - 8.0f, dropZone.bottom() - pillH - 8.0f, pillW, pillH);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(15, 23, 42, 220));
                p.drawRoundedRect(gPill, 4.0, 4.0);

                QRectF btnL(gPill.left(), gPill.top(), 22.0f, pillH);
                QRectF txtM(gPill.left() + 22.0f, gPill.top(), 42.0f, pillH);
                QRectF btnR(gPill.left() + 64.0f, gPill.top(), 22.0f, pillH);

                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(QColor(56, 189, 248));
                p.drawText(btnL, Qt::AlignCenter, "◀");
                p.drawText(btnR, Qt::AlignCenter, "▶");
                p.setFont(makeNodeFont(6.8f, QFont::Normal));
                p.setPen(QColor(226, 232, 240));
                p.drawText(txtM, Qt::AlignCenter, QString("%1 / %2").arg(node.getGalleryIndex() + 1).arg(gallery.size()));
            }

            // Floating action pill at top-right when hovered
            if (node.isImageAreaHovered()) {
                drawImageActionBar(p, dropZone, node.getHoveredImageActionBtn());
            }
        }
    } else {
        p.setFont(makeNodeFont(9.0f));
        p.setPen(QColor(148, 163, 184));
        p.drawText(dropZone, Qt::AlignCenter, "🖼️ Drop image or click to browse");
    }
}

void paintImageOutput(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const float contentW = context.contentWidth;

    // Layout dimensions matching React design
    const Canvas::ImageOutputLayout layout(node);
    const float actionRowH = layout.actionRowH;
    const float actionRowY = layout.actionRowY;
    const float batchBoxH = layout.batchBoxH;
    const float batchBoxY = layout.batchBoxY;
    const float autoDownloadH = layout.autoDownloadH;
    const float autoDownloadY = layout.autoDownloadY;
    const float aspectBoxH = layout.aspectBoxH;
    const float aspectLabelH = layout.aspectLabelH;
    const float aspectBoxY = layout.aspectBoxY;
    const float aspectLabelY = layout.aspectLabelY;
    const float modelBoxH = layout.modelBoxH;
    const float modelLabelH = layout.modelLabelH;
    const float modelBoxY = layout.modelBoxY;
    const float modelLabelY = layout.modelLabelY;
    const float topBarH = layout.topBarH;
    const float topBarY = layout.topBarY;
    const float imageBoxY = layout.imageBoxY;
    const float imageBoxH = layout.imageBoxH;

    // Provider Pill on Left: [ ✨ Gemini ▾ ] or [ ⚡ Comfy ▾ ]
    std::string prov = node.getProperty("provider", "gemini");
    bool isComfy = (prov == "comfy-local");
    QRectF provPill(10, topBarY, 86, topBarH);
    p.setPen(QPen(isComfy ? QColor(245, 158, 11) : QColor(56, 189, 248), 1.0));
    p.setBrush(isComfy ? QColor(45, 30, 15) : QColor(15, 30, 48));
    p.drawRoundedRect(provPill, 4.0, 4.0);
    p.setFont(makeNodeFont(7.0f, QFont::Bold));
    p.setPen(isComfy ? QColor(251, 191, 36) : QColor(56, 189, 248));
    p.drawText(provPill, Qt::AlignCenter, isComfy ? "⚡ Comfy ▾" : "✨ Gemini ▾");

    // Quality & Format Pill on Right: [ High • PNG ▾ ]
    QString qText = QString::fromStdString(node.getQuality());
    if (qText.isEmpty()) qText = "High";
    qText[0] = qText[0].toUpper();
    QString fmtText = QString::fromStdString(node.getOutputFormat()).toUpper();
    if (fmtText.isEmpty()) fmtText = "PNG";
    QString qfLabel = QString("%1 • %2 ▾").arg(qText).arg(fmtText);
    float qfW = 96.0f;
    QRectF qfPill(10 + contentW - qfW, topBarY, qfW, topBarH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(15, 23, 42));
    p.drawRoundedRect(qfPill, 4.0, 4.0);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(QColor(226, 232, 240));
    p.drawText(qfPill, Qt::AlignCenter, qfLabel);

    // 1. Image Preview Box
    QRectF imgContainer(10, imageBoxY, contentW, imageBoxH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(30, 41, 59));
    p.drawRoundedRect(imgContainer, 6.0, 6.0);

    std::string dispImg = !node.getOutputImagePath().empty() ? node.getOutputImagePath() : node.getImagePathA();
    if (!dispImg.empty() && QFile::exists(QString::fromStdString(dispImg))) {
        QImage preview(QString::fromStdString(dispImg));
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
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(15, 23, 42, 220));
                p.drawRoundedRect(bigCopy, 16.0, 16.0);
                p.drawRoundedRect(bigSave, 16.0, 16.0);
                // Single-color vector paths, matching the application's flat icons.
                p.setPen(QPen(QColor(203,213,225),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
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
                p.setPen(QPen(QColor(71, 85, 105), 1.0));
                p.setBrush(QColor(15, 23, 42, 230));
                p.drawRoundedRect(exp169, 3.0, 3.0);
                p.drawRoundedRect(exp916, 3.0, 3.0);
                p.setFont(makeNodeFont(6.8f, QFont::Bold));
                p.setPen(QColor(226, 232, 240));
                p.drawText(exp169, Qt::AlignCenter, "16:9");
                p.drawText(exp916, Qt::AlignCenter, "9:16");
            }
        }
    } else {
        p.setFont(makeNodeFont(9.0f));
        p.setPen(QColor(100, 116, 139));
        p.drawText(imgContainer, Qt::AlignCenter, "Image will appear here");
    }

    // Generating overlay
    if (node.isGenerating()) {
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(imgContainer.adjusted(1, 1, -1, -1), 5.0, 5.0);
        p.setClipPath(clip);
        p.fillRect(imgContainer, QColor(15, 23, 42, 210));

        p.setFont(makeNodeFont(9.0f, QFont::Bold));
        p.setPen(QColor(56, 189, 248));
        p.drawText(imgContainer, Qt::AlignCenter, "⏳ Generating Image...");
        p.restore();
    }

    // 2. Prompt Text Area Box
    renderNodeTextField(p, node, "content", textController);

    // 3. Generation Model Field
    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(10, modelLabelY, contentW, modelLabelH), Qt::AlignLeft | Qt::AlignVCenter, "Generation Model");

    QRectF modelSelectBox(10, modelBoxY, contentW, modelBoxH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(modelSelectBox, 6.0, 6.0);

    // Left Arrow (<)
    float leftChvX = modelSelectBox.left() + 14.0f;
    float leftChvY = modelSelectBox.center().y();
    p.setPen(QPen(QColor(56, 189, 248), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(leftChvX + 2.5, leftChvY - 4.5), QPointF(leftChvX - 2.5, leftChvY));
    p.drawLine(QPointF(leftChvX - 2.5, leftChvY), QPointF(leftChvX + 2.5, leftChvY + 4.5));

    // Right Arrow (>)
    float rightChvX = modelSelectBox.right() - 14.0f;
    float rightChvY = modelSelectBox.center().y();
    p.drawLine(QPointF(rightChvX - 2.5, rightChvY - 4.5), QPointF(rightChvX + 2.5, rightChvY));
    p.drawLine(QPointF(rightChvX + 2.5, rightChvY), QPointF(rightChvX - 2.5, rightChvY + 4.5));

    p.setFont(makeNodeFont(8.5f, QFont::Normal));
    p.setPen(QColor(248, 250, 252));
    QString modelDisplay = getModelDisplayName(node.getModel());
    p.drawText(modelSelectBox.adjusted(26, 0, -26, 0), Qt::AlignLeft | Qt::AlignVCenter, modelDisplay);

    // 4. Aspect Ratio Field
    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(10, aspectLabelY, contentW, aspectLabelH), Qt::AlignLeft | Qt::AlignVCenter, "Aspect Ratio");

    QRectF aspectSelectBox(10, aspectBoxY, contentW, aspectBoxH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(aspectSelectBox, 6.0, 6.0);

    // Left Arrow (<)
    leftChvX = aspectSelectBox.left() + 14.0f;
    leftChvY = aspectSelectBox.center().y();
    p.setPen(QPen(QColor(56, 189, 248), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(leftChvX + 2.5, leftChvY - 4.5), QPointF(leftChvX - 2.5, leftChvY));
    p.drawLine(QPointF(leftChvX - 2.5, leftChvY), QPointF(leftChvX + 2.5, leftChvY + 4.5));

    // Right Arrow (>)
    rightChvX = aspectSelectBox.right() - 14.0f;
    rightChvY = aspectSelectBox.center().y();
    p.drawLine(QPointF(rightChvX - 2.5, rightChvY - 4.5), QPointF(rightChvX + 2.5, rightChvY));
    p.drawLine(QPointF(rightChvX + 2.5, rightChvY), QPointF(rightChvX - 2.5, rightChvY + 4.5));

    p.setFont(makeNodeFont(8.5f, QFont::Normal));
    p.setPen(QColor(248, 250, 252));
    QString arDisplay = QString::fromStdString(node.getAspectRatio().empty() ? "1:1" : node.getAspectRatio());
    p.drawText(aspectSelectBox.adjusted(26, 0, -26, 0), Qt::AlignLeft | Qt::AlignVCenter, arDisplay);

    // 5. Auto Download panel: independent from Batch API request mode.
    QRectF downloadBox(10, autoDownloadY, contentW, autoDownloadH);
    const bool autoDownload=node.isAutoDownload();
    p.setPen(QPen(autoDownload?QColor(8,145,178):QColor(51,65,85,160),1));
    p.setBrush(autoDownload?QColor(15,23,42):QColor(30,41,59,100));
    p.drawRoundedRect(downloadBox,6,6);
    p.setPen(Qt::NoPen); p.setBrush(autoDownload?QColor(6,182,212):QColor(100,116,139));
    p.drawEllipse(QPointF(downloadBox.left()+14,downloadBox.top()+12),3,3);
    p.setFont(makeNodeFont(8.0f,QFont::DemiBold)); p.setPen(QColor(203,213,225));
    p.drawText(downloadBox.adjusted(24,4,-44,-22),Qt::AlignLeft|Qt::AlignVCenter,"Auto Download");
    QRectF downloadSwitch(downloadBox.right()-36,downloadBox.top()+5,28,14);
    p.setPen(Qt::NoPen); p.setBrush(autoDownload?QColor(2,132,199):QColor(71,85,105));
    p.drawRoundedRect(downloadSwitch,7,7); p.setBrush(Qt::white);
    p.drawEllipse(QRectF(autoDownload?downloadSwitch.right()-11:downloadSwitch.left()+3,downloadSwitch.top()+2,10,10));
    p.setFont(makeNodeFont(7.0f)); p.setPen(autoDownload?QColor(56,189,248):QColor(100,116,139));
    p.drawText(downloadBox.adjusted(10,22,-10,-4),Qt::AlignLeft|Qt::AlignVCenter,
               autoDownload?"Save generated images automatically":"Enable to save generated images to disk");

    // 6. Batch API Mode Container
    QRectF batchBox(10, batchBoxY, contentW, batchBoxH);
    p.setPen(QPen(node.isBatchApiMode() ? QColor(8, 145, 178) : QColor(51, 65, 85, 160), 1.0));
    p.setBrush(node.isBatchApiMode() ? QColor(15, 23, 42) : QColor(30, 41, 59, 100));
    p.drawRoundedRect(batchBox, 6.0, 6.0);

    // Bullet dot
    p.setPen(Qt::NoPen);
    p.setBrush(node.isBatchApiMode() ? QColor(6, 182, 212) : QColor(100, 116, 139));
    p.drawEllipse(QPointF(batchBox.left() + 14.0f, batchBox.top() + 12.0f), 3.0, 3.0);

    // Label "Batch API Mode"
    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    p.setPen(QColor(203, 213, 225));
    p.drawText(QRectF(batchBox.left() + 24.0f, batchBox.top() + 4.0f, 95.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, "Batch API Mode");

    // Badge "-50% Cost"
    QRectF badgeRect(batchBox.left() + 124.0f, batchBox.top() + 4.0f, 54.0f, 16.0f);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(15, 23, 42));
    p.drawRoundedRect(badgeRect, 3.0, 3.0);
    p.setFont(makeNodeFont(7.0f, QFont::Bold));
    p.setPen(QColor(56, 189, 248));
    p.drawText(badgeRect, Qt::AlignCenter, "-50% Cost");

    // Toggle Switch
    float swW = 28.0f;
    float swH = 14.0f;
    QRectF swRect(batchBox.right() - swW - 8.0f, batchBox.top() + 5.0f, swW, swH);
    p.setPen(Qt::NoPen);
    p.setBrush(node.isBatchApiMode() ? QColor(2, 132, 199) : QColor(71, 85, 105));
    p.drawRoundedRect(swRect, 7.0, 7.0);

    float knobX = node.isBatchApiMode() ? (swRect.right() - 11.0f) : (swRect.left() + 3.0f);
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(knobX, swRect.top() + 2.0f, 10.0f, 10.0f));

    // Subtitle
    p.setFont(makeNodeFont(7.0f));
    p.setPen(node.isBatchApiMode() ? QColor(56, 189, 248) : QColor(100, 116, 139));
    p.drawText(QRectF(batchBox.left() + 10.0f, batchBox.top() + 22.0f, contentW - 20.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, node.isBatchApiMode() ? "⏳ Batch API Active (Delayed ~24h, -50% cost)" : "Standard generation — immediate requests");

    // 7. Bottom Action Row
    QRectF genBtn(10, actionRowY, contentW - 40.0f, actionRowH);
    p.setPen(Qt::NoPen);
    if (node.isGenerating()) {
        p.setBrush(QColor(225, 29, 72));
        p.drawRoundedRect(genBtn, 6.0, 6.0);
        p.setFont(makeNodeFont(9.0f, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(genBtn, Qt::AlignCenter, "🛑 Cancel Generation");
    } else {
        p.setBrush(node.isBatchApiMode() ? QColor(8, 145, 178) : QColor(2, 132, 199));
        p.drawRoundedRect(genBtn, 6.0, 6.0);
        p.setFont(makeNodeFont(9.0f, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(genBtn, Qt::AlignCenter, node.isBatchApiMode() ? "Generate Image (Batch)" : "Generate Image");
    }

    // Right Play/Execute Chain Button
    QRectF chainBtn(10 + contentW - 34.0f, actionRowY, 34.0f, actionRowH);
    p.setBrush(QColor(16, 185, 129));
    p.drawRoundedRect(chainBtn, 6.0, 6.0);

    // Circled play triangle
    float ccx = chainBtn.center().x();
    float ccy = chainBtn.center().y();
    p.setPen(QPen(Qt::white, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(ccx, ccy), 9.0, 9.0);

    QPolygonF tri;
    tri << QPointF(ccx - 2.5, ccy - 4.5)
        << QPointF(ccx + 4.5, ccy)
        << QPointF(ccx - 2.5, ccy + 4.5);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawPolygon(tri);
}

} // namespace Rendering::Nodes
