#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "canvas/EditorCanvasPaging.h"
#include "services/PreviewImageCache.h"
#include <QPainterPath>
#include <QFile>

namespace Rendering::Nodes {

void paintImageEditor(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const float nw = context.width;
    const float contentY = context.contentY;
    const float contentH = context.contentHeight;

    float leftW = 380.0f;
    float leftX = 10.0f;
    float rightX = leftX + leftW + 12.0f;
    float rightW = nw - rightX - 10.0f;

    // ==========================================
    // LEFT PANE (INPUTS, BATCH, SEQUENCE, PROMPT)
    // ==========================================
    // 1. Input Images Section Header
    float inHdrY = contentY;
    float inHdrH = 26.0f;
    QRectF inHdrRect(leftX, inHdrY, leftW, inHdrH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(30, 41, 59));
    p.drawRoundedRect(inHdrRect, 4.0, 4.0);

    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(QColor(241, 245, 249));
    p.drawText(QRectF(leftX + 8, inHdrY, 120, inHdrH), Qt::AlignVCenter | Qt::AlignLeft, Canvas::EditorCanvasPaging::sourceB(node) ? "Input B ▾" : "Input A ▾");
    auto drawPage=[&](float x,float y,bool output) {
        p.setPen(QColor(148,163,184));p.drawText(Canvas::EditorCanvasPaging::previous(x,y),Qt::AlignCenter,"◀");
        p.drawText(Canvas::EditorCanvasPaging::next(x,y),Qt::AlignCenter,"▶");
        p.drawText(Canvas::EditorCanvasPaging::label(x,y),Qt::AlignCenter,QString("%1 / %2").arg(Canvas::EditorCanvasPaging::page(node,output)+1).arg(Canvas::EditorCanvasPaging::pageCount(node,output)));
    };
    drawPage(leftX+136,inHdrY,false);

    // Input header action icons [📄] [🔗] [🔄]
    float iconX = leftX + leftW - 20.0f;
    p.setFont(makeNodeFont(8.0f));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(iconX - 44.0f, inHdrY, 18, inHdrH), Qt::AlignCenter, "📄");
    p.drawText(QRectF(iconX - 22.0f, inHdrY, 18, inHdrH), Qt::AlignCenter, "⚙");
    p.drawText(QRectF(iconX, inHdrY, 18, inHdrH), Qt::AlignCenter, "🔄");

    // 2. Input Thumbnails Grid (4 columns x 3 rows = 12 slots)
    float inGridY = inHdrY + inHdrH + 6.0f;
    int inCols = 4;
    int inRows = 3;
    float slotGap = 4.0f;
    float slotW = (leftW - (inCols - 1) * slotGap) / static_cast<float>(inCols);
    float slotH = 58.0f;
    float inGridH = inRows * slotH + (inRows - 1) * slotGap;

    const auto& inImgs = Canvas::EditorCanvasPaging::inputs(node);
    for (int r = 0; r < inRows; ++r) {
        for (int c = 0; c < inCols; ++c) {
            int slotIdx = Canvas::EditorCanvasPaging::index(node,false,r * inCols + c);
            if(slotIdx>=Canvas::EditorCanvasPaging::limit)continue;
            float sx = leftX + c * (slotW + slotGap);
            float sy = inGridY + r * (slotH + slotGap);
            QRectF slotRect(sx, sy, slotW, slotH);

            bool isChecked = Canvas::EditorCanvasPaging::sourceB(node) || node.isEditorInputChecked(slotIdx);
            bool hasImg = (slotIdx < static_cast<int>(inImgs.size()) && !inImgs[slotIdx].empty() && QFile::exists(QString::fromStdString(inImgs[slotIdx])));
            // Source B has its own reference list; it is never an A frame.
            std::string sPath;
            if (hasImg) {
                sPath = inImgs[slotIdx];
            } else if (slotIdx == 0 && !Canvas::EditorCanvasPaging::fallback(node).empty() && QFile::exists(QString::fromStdString(Canvas::EditorCanvasPaging::fallback(node)))) {
                sPath = Canvas::EditorCanvasPaging::fallback(node);
                hasImg = true;

            }

            p.setPen(QPen(hasImg ? QColor(56, 189, 248, 140) : QColor(51, 65, 85, 120), 1.0, hasImg ? Qt::SolidLine : Qt::DashLine));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(slotRect, 4.0, 4.0);

            if (hasImg) {
                QImage simg=Services::PreviewImageCache::instance().get(QString::fromStdString(sPath),int(std::max(slotRect.width(),slotRect.height())*p.worldTransform().m11()*p.device()->devicePixelRatioF()));
                if (!simg.isNull()) {
                    p.save();
                    QPainterPath sc;
                    sc.addRoundedRect(slotRect.adjusted(1, 1, -1, -1), 3.0, 3.0);
                    p.setClipPath(sc);
                    QSizeF scaled = QSizeF(simg.size()).scaled(slotRect.size(), Qt::KeepAspectRatioByExpanding);
                    QRectF str(
                        slotRect.x() + (slotRect.width() - scaled.width()) * 0.5f,
                        slotRect.y() + (slotRect.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(str, simg);
                    p.restore();
                }
            } else {
                p.setFont(makeNodeFont(7.0f));
                p.setPen(QColor(100, 116, 139));
                p.drawText(slotRect, Qt::AlignCenter, "Drop/Click");
            }

            // Checkbox top-left
            QRectF chkBox(sx + 3.0f, sy + 3.0f, 12.0f, 12.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(isChecked ? QColor(2, 132, 199) : QColor(15, 23, 42, 200));
            if(!Canvas::EditorCanvasPaging::sourceB(node)) p.drawRoundedRect(chkBox, 2.0, 2.0);
            if (isChecked && !Canvas::EditorCanvasPaging::sourceB(node)) {
                p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawLine(QPointF(chkBox.left() + 2.5, chkBox.top() + 6.0), QPointF(chkBox.left() + 5.0, chkBox.top() + 9.0));
                p.drawLine(QPointF(chkBox.left() + 5.0, chkBox.top() + 9.0), QPointF(chkBox.left() + 9.5, chkBox.top() + 3.0));
            }

            // Slot label bottom-left
            p.setFont(makeNodeFont(6.5f, QFont::Bold));
            p.setPen(QColor(241, 245, 249));
            p.drawText(QRectF(sx + 4.0f, sy + slotH - 14.0f, 24.0f, 12.0f), Qt::AlignLeft | Qt::AlignVCenter, QString("#%1").arg(slotIdx + 1));
        }
    }

    // 3. Batch API Mode Container
    float batchBoxY = inGridY + inGridH + 8.0f;
    float batchBoxH = 40.0f;
    QRectF batchBox(leftX, batchBoxY, leftW, batchBoxH);
    p.setPen(QPen(node.isBatchApiMode() ? QColor(8, 145, 178) : QColor(51, 65, 85, 160), 1.0));
    p.setBrush(node.isBatchApiMode() ? QColor(15, 23, 42) : QColor(30, 41, 59, 100));
    p.drawRoundedRect(batchBox, 5.0, 5.0);

    // Dot
    p.setPen(Qt::NoPen);
    p.setBrush(node.isBatchApiMode() ? QColor(6, 182, 212) : QColor(100, 116, 139));
    p.drawEllipse(QPointF(batchBox.left() + 12.0f, batchBox.top() + 12.0f), 3.0, 3.0);

    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(QColor(203, 213, 225));
    p.drawText(QRectF(batchBox.left() + 22.0f, batchBox.top() + 4.0f, 95.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, "Batch API Mode");

    // Badge -50% Cost
    QRectF costBadge(batchBox.left() + 120.0f, batchBox.top() + 4.0f, 54.0f, 15.0f);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(15, 23, 42));
    p.drawRoundedRect(costBadge, 3.0, 3.0);
    p.setFont(makeNodeFont(6.5f, QFont::Bold));
    p.setPen(QColor(56, 189, 248));
    p.drawText(costBadge, Qt::AlignCenter, "-50% Cost");

    // Toggle switch on right
    float bswW = 26.0f;
    float bswH = 13.0f;
    QRectF bswRect(batchBox.right() - bswW - 8.0f, batchBox.top() + 5.0f, bswW, bswH);
    p.setPen(Qt::NoPen);
    p.setBrush(node.isBatchApiMode() ? QColor(2, 132, 199) : QColor(71, 85, 105));
    p.drawRoundedRect(bswRect, 6.5, 6.5);
    float bknobX = node.isBatchApiMode() ? (bswRect.right() - 10.0f) : (bswRect.left() + 2.5f);
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(bknobX, bswRect.top() + 1.5f, 9.5f, 9.5f));

    // Subtitle
    p.setFont(makeNodeFont(6.5f));
    p.setPen(node.isBatchApiMode() ? QColor(56, 189, 248) : QColor(100, 116, 139));
    p.drawText(QRectF(batchBox.left() + 10.0f, batchBox.top() + 21.0f, leftW - 20.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, node.isBatchApiMode() ? "⏳ Batch API Active (Delayed ~24h, -50% cost)" : "Standard generation — immediate requests");

    // 4. Sequence Mode Container (Purple/Indigo accent)
    float seqBoxY = batchBoxY + batchBoxH + 8.0f;
    float seqBoxH = node.isSequenceMode() ? 112.0f : 52.0f;
    QRectF seqBox(leftX, seqBoxY, leftW, seqBoxH);
    p.setPen(QPen(node.isSequenceMode() ? QColor(139, 92, 246) : QColor(51, 65, 85), 1.0));
    p.setBrush(node.isSequenceMode() ? QColor(30, 24, 52) : QColor(24, 30, 42));
    p.drawRoundedRect(seqBox, 6.0, 6.0);

    // Sequence Mode Header
    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(node.isSequenceMode() ? QColor(196, 181, 253) : QColor(203, 213, 225));
    p.drawText(QRectF(seqBox.left() + 10.0f, seqBox.top() + 6.0f, 150.0f, 18.0f), Qt::AlignLeft | Qt::AlignVCenter, "🎞️ Sequence Mode");

    // Sequence Toggle Switch
    QRectF sswRect(seqBox.right() - bswW - 8.0f, seqBox.top() + 7.0f, bswW, bswH);
    p.setPen(Qt::NoPen);
    p.setBrush(node.isSequenceMode() ? QColor(147, 51, 234) : QColor(71, 85, 105));
    p.drawRoundedRect(sswRect, 6.5, 6.5);
    float sknobX = node.isSequenceMode() ? (sswRect.right() - 10.0f) : (sswRect.left() + 2.5f);
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(sknobX, sswRect.top() + 1.5f, 9.5f, 9.5f));

    // Sub-checkboxes
    struct SeqOption {
        bool checked;
        QString label;
    };
    std::vector<SeqOption> seqOpts = {
        { node.isSequentialCombinationMode(), "Sequential Image Combination" },
        { node.isSequentialPromptMode(), "Sequential Prompt Combination" },
        { node.isSequentialEditingWithPrompts(), "Sequential Editing with Prompts" }
    };

    float optY = seqBox.top() + 30.0f;
    for (size_t i = 0; node.isSequenceMode() && i < seqOpts.size(); ++i) {
        QRectF oChk(seqBox.left() + 10.0f, optY + (i * 24.0f) + 4.0f, 13.0f, 13.0f);
        p.setPen(QPen(QColor(99, 102, 241), 1.0));
        p.setBrush(seqOpts[i].checked ? QColor(124, 58, 237) : QColor(15, 23, 42));
        p.drawRoundedRect(oChk, 2.5, 2.5);
        if (seqOpts[i].checked) {
            p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(oChk.left() + 2.5, oChk.top() + 6.5), QPointF(oChk.left() + 5.5, oChk.top() + 9.5));
            p.drawLine(QPointF(oChk.left() + 5.5, oChk.top() + 9.5), QPointF(oChk.left() + 10.5, oChk.top() + 3.5));
        }

        p.setFont(makeNodeFont(7.5f, QFont::Normal));
        p.setPen(seqOpts[i].checked ? QColor(241, 245, 249) : QColor(148, 163, 184));
        p.drawText(QRectF(seqBox.left() + 30.0f, optY + (i * 24.0f), leftW - 40.0f, 20.0f), Qt::AlignLeft | Qt::AlignVCenter, seqOpts[i].label);
    }

    // 5. Prompt Text Box
    float promptHdrY = seqBoxY + seqBoxH + 8.0f;
    float promptHdrH = 24.0f;
    QRectF promptHdr(leftX, promptHdrY, leftW, promptHdrH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(30, 41, 59));
    p.drawRoundedRect(promptHdr, 4.0, 4.0);

    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(QColor(241, 245, 249));
    p.drawText(QRectF(leftX + 8.0f, promptHdrY, 80.0f, promptHdrH), Qt::AlignLeft | Qt::AlignVCenter, "📖 Library ▾");

    // Trash icon on right
    p.setFont(makeNodeFont(7.5f));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(leftX + leftW - 22.0f, promptHdrY, 18.0f, promptHdrH), Qt::AlignCenter, "🗑️");

    renderNodeTextField(p, node, "content", textController);

    // ==========================================
    // RIGHT PANE (OUTPUT PANEL & CONTROLS)
    // ==========================================
    // 1. Output Images Header Bar
    float outHdrY = contentY;
    float outHdrH = 26.0f;
    QRectF outHdr(rightX, outHdrY, rightW, outHdrH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(30, 41, 59));
    p.drawRoundedRect(outHdr, 4.0, 4.0);

    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(QColor(241, 245, 249));
    p.drawText(QRectF(rightX + 8.0f, outHdrY, 110.0f, outHdrH), Qt::AlignLeft | Qt::AlignVCenter, "Output Images");

    // Count pills: Total: 12  Done: 0  Selected: 12
    const auto& outImgs = node.getEditorOutputImages();
    int totalFrames = Canvas::EditorCanvasPaging::outputCount(node);
    int doneCount = 0;
    for (const auto& oi : outImgs) {
        if (!oi.empty() && QFile::exists(QString::fromStdString(oi))) doneCount++;
    }
    int selCount = 0;
    for (int i = 0; i < totalFrames; ++i) {
        if (node.isEditorOutputChecked(i)) selCount++;
    }

    p.setFont(makeNodeFont(7.5f));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(rightX + 120.0f, outHdrY, 220.0f, outHdrH), Qt::AlignLeft | Qt::AlignVCenter,
        QString("Total: %1   Done: %2   Selected: %3").arg(totalFrames).arg(doneCount).arg(selCount));

    drawPage(rightX+340,outHdrY,true);

    // Clear state pill on right
    QRectF clearStatePill(rightX + rightW - 86.0f, outHdrY + 3.0f, 80.0f, 20.0f);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    p.setBrush(QColor(15, 23, 42));
    p.drawRoundedRect(clearStatePill, 3.0, 3.0);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(QColor(203, 213, 225));
    p.drawText(clearStatePill, Qt::AlignCenter, "🧹 Clear State");

    // 2. Toolbar (Range selector & action buttons)
    float toolY = outHdrY + outHdrH + 6.0f;
    float toolH = 28.0f;
    QRectF toolRect(rightX, toolY, rightW, toolH);
    p.setPen(QPen(QColor(51, 65, 85, 120), 1.0));
    p.setBrush(QColor(24, 32, 47));
    p.drawRoundedRect(toolRect, 4.0, 4.0);

    // Left side: Range [ 1 ⇅ ] - [ 12 ⇅ ] [ < > ] [✓]
    float rX = rightX + 6.0f;
    QRectF rBox1(rX, toolY + 3.0f, 44.0f, 22.0f);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(rBox1, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(QColor(241, 245, 249));
    p.drawText(rBox1, Qt::AlignCenter, QString("%1 ⇅").arg(node.getEditorRangeStart()));

    rX += 48.0f;
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(rX, toolY, 12.0f, toolH), Qt::AlignCenter, "-");
    rX += 16.0f;

    QRectF rBox2(rX, toolY + 3.0f, 44.0f, 22.0f);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(rBox2, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(QColor(241, 245, 249));
    p.drawText(rBox2, Qt::AlignCenter, QString("%1 ⇅").arg(node.getEditorRangeEnd()));

    rX += 48.0f;
    // Quick Range apply check
    QRectF rApply(rX, toolY + 3.0f, 22.0f, 22.0f);
    p.setPen(QPen(QColor(13, 148, 136), 1.0));
    p.setBrush(QColor(19, 78, 74, 180));
    p.drawRoundedRect(rApply, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(QColor(45, 212, 191));
    p.drawText(rApply, Qt::AlignCenter, "✓");

    // Right side Action Buttons: [✓] [⊘] [⇄] [▶] [⬇] [📁] [🗑️] [🔄]
    struct ToolAction {
        QString label;
        QColor bg;
        QColor fg;
    };
    std::vector<ToolAction> tActions = {
        { "✓", QColor(30, 41, 59), QColor(241, 245, 249) },   // Select all
        { "⊘", QColor(30, 41, 59), QColor(148, 163, 184) },   // Deselect all
        { "⇄", QColor(30, 41, 59), QColor(241, 245, 249) },   // Invert selection
        { "▶", QColor(16, 185, 129, 180), QColor(255, 255, 255) }, // Run
        { "⬇", QColor(30, 41, 59), QColor(241, 245, 249) },   // Download selected
        { "📦", QColor(30, 41, 59), QColor(241, 245, 249) },   // Export ZIP
        { "📝", QColor(30, 41, 59), QColor(241, 245, 249) },   // Send to Note
        { "🔄", QColor(30, 41, 59), QColor(241, 245, 249) }    // Sync Prompts / Refresh
    };

    float tBtnW = 24.0f;
    float tBtnGap = 4.0f;
    float tStartX = rightX + rightW - (tActions.size() * (tBtnW + tBtnGap)) - 4.0f;
    for (size_t i = 0; i < tActions.size(); ++i) {
        QRectF btnR(tStartX + i * (tBtnW + tBtnGap), toolY + 2.0f, tBtnW, 24.0f);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(tActions[i].bg);
        p.drawRoundedRect(btnR, 3.0, 3.0);
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(tActions[i].fg);
        p.drawText(btnR, Qt::AlignCenter, tActions[i].label);
    }

    // 3. Bottom Controls Row (Height 42px)
    float botCtrlH = 40.0f;
    float botCtrlY = contentY + contentH - botCtrlH;
    QRectF botCtrlRect(rightX, botCtrlY, rightW, botCtrlH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(20, 27, 39));
    p.drawRoundedRect(botCtrlRect, 6.0, 6.0);

    // Controls inside bottom bar:
    // Arrows < >
    float bx = rightX + 6.0f;
    QRectF arrLeft(bx, botCtrlY + 6.0f, 20.0f, 28.0f);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(arrLeft, 3.0, 3.0);
    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(QColor(56, 189, 248));
    p.drawText(arrLeft, Qt::AlignCenter, "<");

    bx += 24.0f;
    QRectF arrRight(bx, botCtrlY + 6.0f, 20.0f, 28.0f);
    p.drawRoundedRect(arrRight, 3.0, 3.0);
    p.drawText(arrRight, Qt::AlignCenter, ">");

    // Model Selector Pill (e.g. 🍌✨ Nano Banana Pro 3.0)
    bx += 26.0f;
    float modelPillW = 160.0f;
    QRectF modelPill(bx, botCtrlY + 6.0f, modelPillW, 28.0f);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(modelPill, 4.0, 4.0);

    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(QColor(248, 250, 252));
    QString mName = getModelDisplayName(node.getModel());
    p.drawText(modelPill.adjusted(6, 0, -18, 0), Qt::AlignLeft | Qt::AlignVCenter, mName);
    p.setFont(makeNodeFont(6.5f));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(modelPill.right() - 16.0f, botCtrlY + 6.0f, 14.0f, 28.0f), Qt::AlignCenter, "▾");

    // Aspect Ratio Pill [ 1:1 ▾ ]
    bx += modelPillW + 6.0f;
    float arPillW = 68.0f;
    QRectF arPill(bx, botCtrlY + 6.0f, arPillW, 28.0f);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(arPill, 4.0, 4.0);

    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(QColor(248, 250, 252));
    QString arVal = QString::fromStdString(node.getAspectRatio().empty() ? "1:1" : node.getAspectRatio());
    p.drawText(arPill.adjusted(6, 0, -14, 0), Qt::AlignLeft | Qt::AlignVCenter, arVal);
    p.setFont(makeNodeFont(6.5f));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(arPill.right() - 14.0f, botCtrlY + 6.0f, 12.0f, 28.0f), Qt::AlignCenter, "▾");

    // Resolution Pill [ 1K ▾ ]
    bx += arPillW + 6.0f;
    float resPillW = 58.0f;
    QRectF resPill(bx, botCtrlY + 6.0f, resPillW, 28.0f);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(resPill, 4.0, 4.0);

    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(QColor(248, 250, 252));
    QString resVal = QString::fromStdString(node.getResolution().empty() ? "1K" : node.getResolution());
    p.drawText(resPill.adjusted(6, 0, -14, 0), Qt::AlignLeft | Qt::AlignVCenter, resVal);
    p.setFont(makeNodeFont(6.5f));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(resPill.right() - 14.0f, botCtrlY + 6.0f, 12.0f, 28.0f), Qt::AlignCenter, "▾");

    // Provider Pill [ ✨ Gemini ▾ ] / [ ⚡ Comfy ▾ ]
    bx += resPillW + 6.0f;
    float provPillW = 84.0f;
    QRectF provPill(bx, botCtrlY + 6.0f, provPillW, 28.0f);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    std::string curProv = node.getProperty("provider", "gemini");
    bool isComfy = (curProv == "comfy-local");
    p.setBrush(isComfy ? QColor(20, 45, 35) : QColor(15, 21, 32));
    p.drawRoundedRect(provPill, 4.0, 4.0);

    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(isComfy ? QColor(52, 211, 153) : QColor(248, 250, 252));
    p.drawText(provPill.adjusted(6, 0, -14, 0), Qt::AlignLeft | Qt::AlignVCenter, isComfy ? "⚡ Comfy" : "✨ Gemini");
    p.setFont(makeNodeFont(6.5f));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(provPill.right() - 14.0f, botCtrlY + 6.0f, 12.0f, 28.0f), Qt::AlignCenter, "▾");

    // Run Selected Button (Blue / Indigo Accent)
    float runBtnW = 120.0f;
    float runBtnX = rightX + rightW - runBtnW - 36.0f;
    QRectF runBtn(runBtnX, botCtrlY + 5.0f, runBtnW, 30.0f);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(59, 130, 246));
    p.drawRoundedRect(runBtn, 5.0, 5.0);

    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(runBtn, Qt::AlignCenter, node.isGenerating() ? "■ Stop" : (node.isSequenceMode() ? "▶ Run Selected" : "▶ Generate Image"));

    // Trash clear button on far right
    QRectF botTrash(rightX + rightW - 30.0f, botCtrlY + 5.0f, 24.0f, 30.0f);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    p.setBrush(QColor(15, 21, 32));
    p.drawRoundedRect(botTrash, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f));
    p.setPen(QColor(248, 113, 113));
    p.drawText(botTrash, Qt::AlignCenter, "🗑️");

    // 4. Output Cards Grid (Between Toolbar and Bottom Controls)
    float outGridY = toolY + toolH + 6.0f;
    float outGridH = botCtrlY - outGridY - 6.0f;

    int outCols = 6;
    int outRows = 2;
    float outGap = 6.0f;
    float cardW = (rightW - (outCols - 1) * outGap) / static_cast<float>(outCols);
    float cardH = (outGridH - (outRows - 1) * outGap) / static_cast<float>(outRows);

    int selOutIdx = node.getEditorSelectedOutputIndex();

    for (int r = 0; r < outRows; ++r) {
        for (int c = 0; c < outCols; ++c) {
            int cardIdx = Canvas::EditorCanvasPaging::index(node,true,r * outCols + c);
            if (cardIdx >= totalFrames) continue;

            float cx = rightX + c * (cardW + outGap);
            float cy = outGridY + r * (cardH + outGap);
            QRectF cardRect(cx, cy, cardW, cardH);

            bool isCardChecked = node.isEditorOutputChecked(cardIdx);
            bool isCardSelected = (cardIdx == selOutIdx);

            bool hasOutImg = (cardIdx < static_cast<int>(outImgs.size()) && !outImgs[cardIdx].empty() && QFile::exists(QString::fromStdString(outImgs[cardIdx])));
            // Fallback to outputImagePath for slot 0
            std::string outPath;
            if (hasOutImg) {
                outPath = outImgs[cardIdx];
            } else if (cardIdx == 0 && !node.getOutputImagePath().empty() && QFile::exists(QString::fromStdString(node.getOutputImagePath()))) {
                outPath = node.getOutputImagePath();
                hasOutImg = true;
            }

            p.setPen(QPen(isCardSelected ? QColor(56, 189, 248) : (hasOutImg ? QColor(51, 65, 85) : QColor(38, 48, 65)), isCardSelected ? 1.5 : 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(cardRect, 5.0, 5.0);

            if (hasOutImg) {
                QImage oimg=Services::PreviewImageCache::instance().get(QString::fromStdString(outPath),int(std::max(cardRect.width(),cardRect.height())*p.worldTransform().m11()*p.device()->devicePixelRatioF()));
                if (!oimg.isNull()) {
                    p.save();
                    QPainterPath cc;
                    cc.addRoundedRect(cardRect.adjusted(1, 1, -1, -1), 4.0, 4.0);
                    p.setClipPath(cc);
                    QSizeF scaled = QSizeF(oimg.size()).scaled(cardRect.size(), Qt::KeepAspectRatio);
                    QRectF otr(
                        cardRect.x() + (cardRect.width() - scaled.width()) * 0.5f,
                        cardRect.y() + (cardRect.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(otr, oimg);
                    p.restore();
                }
            } else {
                // Empty placeholder
                p.setFont(makeNodeFont(7.5f));
                p.setPen(QColor(71, 85, 105));
                p.drawText(cardRect, Qt::AlignCenter, "Frame empty");
            }

            // Card Checkbox at top-left
            QRectF cChk(cx + 4.0f, cy + 4.0f, 13.0f, 13.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(isCardChecked ? QColor(2, 132, 199) : QColor(15, 23, 42, 200));
            p.drawRoundedRect(cChk, 2.5, 2.5);
            if (isCardChecked) {
                p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawLine(QPointF(cChk.left() + 2.5, cChk.top() + 6.5), QPointF(cChk.left() + 5.5, cChk.top() + 9.5));
                p.drawLine(QPointF(cChk.left() + 5.5, cChk.top() + 9.5), QPointF(cChk.left() + 10.5, cChk.top() + 3.5));
            }

            // Card Index Badge at bottom-right
            QRectF bBadge(cardRect.right() - 22.0f, cardRect.bottom() - 16.0f, 18.0f, 12.0f);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(15, 23, 42, 200));
            p.drawRoundedRect(bBadge, 2.0, 2.0);
            p.setFont(makeNodeFont(6.5f, QFont::Bold));
            p.setPen(QColor(203, 213, 225));
            p.drawText(bBadge, Qt::AlignCenter, QString::number(cardIdx + 1));
            const auto frameState=QString::fromStdString(node.getProperty("frame_status_"+std::to_string(cardIdx),""));
            if(!frameState.isEmpty()) {
                QRectF status(cardRect.left()+2,cardRect.bottom()-16,cardRect.width()-26,14);
                p.setPen(Qt::NoPen);p.setBrush(QColor(15,23,42,220));p.drawRoundedRect(status,2,2);
                p.setPen(frameState=="failed" ? QColor(248,113,113) : frameState=="done" ? QColor(52,211,153) : QColor(250,204,21));
                p.drawText(status,Qt::AlignCenter,frameState);
            }
        }
    }
}

} // namespace Rendering::Nodes
