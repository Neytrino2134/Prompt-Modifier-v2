#include "NodePainters.h"
#include "canvas/ImageEditorLayout.h"
#include "services/ModelCatalog.h"
#include "NodePaintPrimitives.h"
#include "rendering/ToggleAnimationManager.h"
#include "canvas/EditorCanvasPaging.h"
#include "services/PreviewImageCache.h"
#include <QPainterPath>
#include <QFile>

namespace Rendering::Nodes {

void paintImageEditor(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const Canvas::ImageEditorLayout layout(node);
    const float contentY=layout.contentY;
    const float leftW=layout.leftW,leftX=layout.leftX,rightX=layout.rightX,rightW=layout.rightW;
    auto button = [&](QRectF rect, QString label, int id, bool checked=false, bool enabled=true) {
        const bool hover=node.getHoveredEditorControl()==id && enabled;
        p.setPen(Qt::NoPen);p.setBrush(checked?QColor(0,126,174):hover?QColor(29,77,101):QColor(24,36,52));
        p.drawRoundedRect(rect,7,7);p.setPen(enabled?QColor(checked?230:195,checked?248:216,255):QColor(78,94,113));
        p.setFont(QFont("Segoe UI",9,QFont::DemiBold));p.drawText(rect.adjusted(5,0,-5,0),Qt::AlignCenter,label);
    };
    auto panel = [&](QRectF rect) {p.setPen(Qt::NoPen);p.setBrush(QColor(18,29,43));p.drawRoundedRect(rect,9,9);};
    auto toggle = [&](QRectF rect,QString title,QString subtitle,int id,bool on) {
        panel(rect);if(node.getHoveredEditorControl()==id){p.setBrush(QColor(26,49,66));p.drawRoundedRect(rect,9,9);}
        p.setFont(QFont("Segoe UI",10,QFont::DemiBold));p.setPen(QColor(217,231,249));
        p.drawText(rect.adjusted(12,4,-66,-24),Qt::AlignLeft|Qt::AlignVCenter,title);
        p.setFont(QFont("Segoe UI",8));p.setPen(QColor(130,153,180));p.drawText(rect.adjusted(12,28,-12,-3),Qt::AlignLeft|Qt::AlignVCenter,subtitle);
        const float prog = ToggleAnimationManager::instance().progress(node.getId(), id, on);
        QRectF track(rect.right()-56,rect.top()+12,44,24);
        p.setPen(Qt::NoPen);
        const int r = static_cast<int>(53 + (0 - 53) * prog);
        const int g = static_cast<int>(69 + (165 - 69) * prog);
        const int b = static_cast<int>(91 + (202 - 91) * prog);
        p.setBrush(QColor(r, g, b));
        p.drawRoundedRect(track,12,12);
        p.setBrush(QColor(231,241,253));
        const float thumbX = track.x() + 3.0f + prog * 20.0f;
        p.drawEllipse(QRectF(thumbX,track.y()+3,18,18));
    };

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

    const auto& inImgs = Canvas::EditorCanvasPaging::inputs(node);
    const auto fallback = Canvas::EditorCanvasPaging::fallback(node);
    int totalImages = 0;
    if (!inImgs.empty()) {
        totalImages = static_cast<int>(inImgs.size());
    } else if (!fallback.empty() && QFile::exists(QString::fromStdString(fallback))) {
        totalImages = 1;
    }

    if (totalImages == 0) {
        float sx = leftX;
        float sy = inGridY;
        QRectF slotRect(sx, sy, slotW, slotH);

        p.setPen(QPen(QColor(51, 65, 85, 140), 1.0, Qt::DashLine));
        p.setBrush(QColor(15, 23, 42, 100));
        p.drawRoundedRect(slotRect, 4.0, 4.0);

        p.setFont(makeNodeFont(12.0f, QFont::DemiBold));
        p.setPen(QColor(100, 116, 139));
        p.drawText(QRectF(sx, sy + 6.0f, slotW, slotH * 0.45f), Qt::AlignCenter, "+");

        p.setFont(makeNodeFont(6.5f));
        p.setPen(QColor(100, 116, 139));
        p.drawText(QRectF(sx, sy + slotH * 0.45f, slotW, slotH * 0.45f), Qt::AlignCenter, "Drop or Click");
    } else {
        int pageOffset = Canvas::EditorCanvasPaging::page(node, false) * (inCols * inRows);
        for (int r = 0; r < inRows; ++r) {
            for (int c = 0; c < inCols; ++c) {
                int localCell = r * inCols + c;
                int slotIdx = pageOffset + localCell;
                if (slotIdx > totalImages || slotIdx >= Canvas::EditorCanvasPaging::limit)
                    continue;

                float sx = leftX + c * (slotW + slotGap);
                float sy = inGridY + r * (slotH + slotGap);
                QRectF slotRect(sx, sy, slotW, slotH);

                if (slotIdx == totalImages) {
                    p.setPen(QPen(QColor(51, 65, 85, 140), 1.0, Qt::DashLine));
                    p.setBrush(QColor(15, 23, 42, 100));
                    p.drawRoundedRect(slotRect, 4.0, 4.0);

                    p.setFont(makeNodeFont(12.0f, QFont::DemiBold));
                    p.setPen(QColor(100, 116, 139));
                    p.drawText(QRectF(sx, sy + 6.0f, slotW, slotH * 0.45f), Qt::AlignCenter, "+");

                    p.setFont(makeNodeFont(6.5f));
                    p.setPen(QColor(100, 116, 139));
                    p.drawText(QRectF(sx, sy + slotH * 0.45f, slotW, slotH * 0.45f), Qt::AlignCenter, "Drop or Click");
                    continue;
                }

                bool isChecked = Canvas::EditorCanvasPaging::sourceB(node) || node.isEditorInputChecked(slotIdx);
                bool hasImg = (slotIdx < static_cast<int>(inImgs.size()) && !inImgs[slotIdx].empty() && QFile::exists(QString::fromStdString(inImgs[slotIdx])));
                std::string sPath;
                if (hasImg) {
                    sPath = inImgs[slotIdx];
                } else if (slotIdx == 0 && !fallback.empty() && QFile::exists(QString::fromStdString(fallback))) {
                    sPath = fallback;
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
    }

    toggle(layout.batch(),"Batch API Mode",node.isBatchApiMode()?"Delayed processing · −50% cost":"Immediate generation",30,node.isBatchApiMode());
    const float seqBoxY=layout.sequenceY,seqBoxH=layout.sequenceH;
    panel(layout.sequence());
    toggle(QRectF(leftX,seqBoxY,leftW,56),"Sequence Mode",node.isSequenceMode()?"Configure frame processing":"Process input images frame by frame",31,node.isSequenceMode());
    if(node.isSequenceMode()) {
        const QStringList labels={"Combine frames","Sequential prompts","Edit with prompts"};
        const bool values[]={node.isSequentialCombinationMode(),node.isSequentialPromptMode(),node.isSequentialEditingWithPrompts()};
        for(int i=0;i<3;++i)button(layout.control(32+i),(values[i]?QString("✓  "):QString("○  "))+labels[i],32+i,values[i]);
    }

    // 5. Prompt Library Bar & Text Box
    auto promptBtn = [&](QRectF rect, int id) {
        p.setPen(Qt::NoPen);
        p.setBrush(node.getHoveredEditorControl() == id ? QColor(29, 77, 101) : QColor(24, 36, 52));
        p.drawRoundedRect(rect, 8.0, 8.0);
    };

    // (A) Prompt Library dropdown button
    promptBtn(layout.promptLibrary(), 50);
    p.setFont(makeNodeFont(10.0f, QFont::DemiBold));
    p.setPen(QColor(222, 238, 255));
    p.drawText(layout.promptLibrary().adjusted(12, 0, -20, 0), Qt::AlignLeft | Qt::AlignVCenter, "Prompt Library");
    p.setFont(makeNodeFont(9.0f, QFont::DemiBold));
    p.setPen(QColor(102, 215, 250));
    p.drawText(layout.promptLibrary().adjusted(0, 0, -10, 0), Qt::AlignRight | Qt::AlignVCenter, "▾");

    // (B) Prompt Library Window button
    const auto winRect = layout.promptLibraryWindow();
    promptBtn(winRect, 51);
    const auto wc = winRect.center();
    p.setPen(QPen(QColor(102, 215, 250), 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(wc.x() - 8, wc.y() - 8, 16, 16), 3, 3);
    p.drawLine(wc + QPointF(-8, -3), wc + QPointF(8, -3));
    p.drawLine(wc + QPointF(-2, -3), wc + QPointF(-2, 8));

    // (C) Actions: + (52), ↻ (53), 🎤 (54)
    for (int i = 0; i < 3; ++i) {
        const auto rect = layout.promptAction(i);
        promptBtn(rect, 52 + i);
        const auto c = rect.center();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(102, 215, 250), 1.8, Qt::SolidLine, Qt::RoundCap));
        if (i == 0) {
            p.drawLine(c + QPointF(-7, 0), c + QPointF(7, 0));
            p.drawLine(c + QPointF(0, -7), c + QPointF(0, 7));
        } else if (i == 1) {
            p.drawArc(QRectF(c.x() - 7, c.y() - 7, 14, 14), 45 * 16, 280 * 16);
            p.drawLine(c + QPointF(2, -7), c + QPointF(7, -7));
            p.drawLine(c + QPointF(7, -7), c + QPointF(7, -2));
        } else {
            p.drawRoundedRect(QRectF(c.x() - 4, c.y() - 9, 8, 12), 4, 4);
            p.drawArc(QRectF(c.x() - 8, c.y() - 7, 16, 16), 180 * 16, 180 * 16);
            p.drawLine(c + QPointF(0, 9), c + QPointF(0, 13));
            p.drawLine(c + QPointF(-5, 13), c + QPointF(5, 13));
        }
    }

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
        p.setPen(Qt::NoPen);
        p.setBrush(node.getHoveredEditorControl()==40+int(i)?QColor(29,77,101):tActions[i].bg);
        p.drawRoundedRect(btnR, 3.0, 3.0);
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(tActions[i].fg);
        p.drawText(btnR, Qt::AlignCenter, tActions[i].label);
    }

    const float botCtrlY=layout.controlsY;
    const auto model=QString::fromStdString(node.getModel());
    QString modelLabel=model;
    for(const auto &entry:Services::Models::images())if(entry.id==model)modelLabel=entry.label;
    panel(layout.model());
    button(layout.model(),"",0);
    p.setPen(QColor(222,238,255));p.setFont(QFont("Segoe UI",12,QFont::DemiBold));
    p.drawText(layout.model().adjusted(14,5,-32,-26),Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(modelLabel,Qt::ElideRight,int(rightW-46)));
    p.setFont(QFont("Segoe UI",8));p.setPen(QColor(139,167,195));
    p.drawText(layout.model().adjusted(14,29,-32,-3),Qt::AlignLeft|Qt::AlignVCenter,model);
    p.setPen(QColor(80,210,245));p.drawText(layout.model().adjusted(rightW-28,0,-8,0),Qt::AlignCenter,"›");
    for(bool resolution:{false,true}) {
        const auto box=resolution?layout.resolutionPanel():layout.ratioPanel();panel(box);
        p.setPen(QColor(167,190,218));p.setFont(QFont("Segoe UI",9,QFont::DemiBold));
        const auto current=QString::fromStdString(resolution?node.getResolution():node.getAspectRatio());
        p.drawText(box.adjusted(12,5,-44,-57),Qt::AlignLeft|Qt::AlignVCenter,(resolution?QString("Resolution · "):QString("Aspect Ratio · "))+current);
        button(layout.more(resolution),"···",resolution?2:1);
        const auto choices=resolution?Canvas::ImageEditorLayout::quickResolutions:Canvas::ImageEditorLayout::quickRatios;
        const auto supported=resolution?Services::Models::resolutions(model):Services::Models::ratios(model);
        for(int i=0;i<4;++i)button(layout.quick(resolution,i),choices[i],(resolution?20:10)+i,current==choices[i],supported.contains(choices[i]));
    }
    toggle(layout.option(0),"Auto Download","Save generated images",3,node.isAutoDownload());
    button(layout.option(1),"Advanced  ›",4);
    const auto provider=node.getProperty("provider","gemini");
    button(layout.option(2),provider=="openai"?"OpenAI  ›":provider=="comfy"?"ComfyUI  ›":"Google  ›",5);
    button(layout.run(),node.isGenerating()?"Generating…":"Generate Images",6,true,!node.isGenerating());
    if(!node.isGenerating()) {
        const auto rect=layout.run();const QPointF origin(rect.left()+17,rect.center().y());
        QPainterPath play;play.moveTo(origin+QPointF(0,-7));play.lineTo(origin+QPointF(11,0));play.lineTo(origin+QPointF(0,7));play.closeSubpath();
        p.setPen(Qt::NoPen);p.setBrush(QColor(230,248,255));p.drawPath(play);
    }
    button(layout.clear(),"×",7);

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
