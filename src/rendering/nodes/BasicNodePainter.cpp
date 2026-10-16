#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "canvas/TextInputLayout.h"
#include "NodePaintPrimitives.h"
#include "core/text/TextNodeStates.h"
#include <QFile>

namespace Rendering::Nodes {

void paintTextInput(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const Canvas::TextInputLayout layout(node);
    auto button=[&](QRectF rect,int id){p.setPen(Qt::NoPen);p.setBrush(UI::Theme::button(node.getHoveredEditorControl()==id?QColor(29,77,101):QColor(24,36,52)));p.drawRoundedRect(rect,8,8);};
    button(layout.library(),0);p.setFont(makeNodeFont(11,QFont::DemiBold));p.setPen(UI::Theme::color(222,238,255));
    p.drawText(layout.library().adjusted(14,0,-24,0),Qt::AlignLeft|Qt::AlignVCenter, UI::I18n::text("Prompt Library"));
    p.setFont(makeNodeFont(9,QFont::DemiBold));p.setPen(UI::Theme::color(102,215,250));
    p.drawText(layout.library().adjusted(0,0,-12,0),Qt::AlignRight|Qt::AlignVCenter, UI::I18n::text("▾"));
    const auto winRect=layout.libraryWindow();button(winRect,4);const auto wc=winRect.center();
    p.setPen(QPen(UI::Theme::color(102,215,250),1.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(wc.x()-8,wc.y()-8,16,16),3,3);p.drawLine(wc+QPointF(-8,-3),wc+QPointF(8,-3));p.drawLine(wc+QPointF(-2,-3),wc+QPointF(-2,8));
    for(int i=0;i<3;++i) {
        const auto rect=layout.action(i);button(rect,i+1);const auto c=rect.center();p.setBrush(Qt::NoBrush);p.setPen(QPen(UI::Theme::color(102,215,250),1.8,Qt::SolidLine,Qt::RoundCap));
        if(i==0){p.drawLine(c+QPointF(-7,0),c+QPointF(7,0));p.drawLine(c+QPointF(0,-7),c+QPointF(0,7));}
        else if(i==1){p.drawArc(QRectF(c.x()-7,c.y()-7,14,14),45*16,280*16);p.drawLine(c+QPointF(2,-7),c+QPointF(7,-7));p.drawLine(c+QPointF(7,-7),c+QPointF(7,-2));}
        else {p.drawRoundedRect(QRectF(c.x()-4,c.y()-9,8,12),4,4);p.drawArc(QRectF(c.x()-8,c.y()-7,16,16),180*16,180*16);p.drawLine(c+QPointF(0,9),c+QPointF(0,13));p.drawLine(c+QPointF(-5,13),c+QPointF(5,13));}
    }

    // Multiline Text Area Box
    renderNodeTextField(p, node, "content", textController);
}

void paintNote(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const float nw = context.width;
    const float nh = context.height;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;

    auto state = Core::Text::NoteNodeState::fromNode(node);

    // Top tab bar (Note vs References) - Styled with Cyan #0891b2 when active
    float tabY = contentY;
    float tabH = 26.0f;
    float tabW = (contentW - 6.0f) * 0.5f;

    QRectF noteTabRect(10.0f, tabY, tabW, tabH);
    QRectF refTabRect(noteTabRect.right() + 6.0f, tabY, tabW, tabH);

    bool isNoteActive = (state.activeTab != "reference");

    // 1. Note Tab button
    p.setPen(Qt::NoPen);
    p.setBrush(isNoteActive ? UI::Theme::color(8, 145, 178) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(noteTabRect, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f, isNoteActive ? QFont::Bold : QFont::Normal));
    p.setPen(isNoteActive ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(noteTabRect, Qt::AlignCenter, UI::I18n::text("📝 Note"));

    // 2. References Tab button
    p.setPen(Qt::NoPen);
    p.setBrush(!isNoteActive ? UI::Theme::color(8, 145, 178) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(refTabRect, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f, !isNoteActive ? QFont::Bold : QFont::Normal));
    p.setPen(!isNoteActive ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(refTabRect, Qt::AlignCenter, UI::I18n::text(QString("🖼️ References (%1)").arg(state.references.size())));

    if (isNoteActive) {
        // (A) Library Dropdown Pill Bar
        float libY = tabY + tabH + 4.0f;
        float libH = 24.0f;
        QRectF libRect(10.0f, libY, contentW, libH);
        p.setPen(QPen(UI::Theme::color(47, 59, 82), 1.0));
        p.setBrush(UI::Theme::color(29, 39, 56));
        p.drawRoundedRect(libRect, 4.0, 4.0);

        // Book icon
        p.setPen(QPen(UI::Theme::color(56, 189, 248), 1.3));
        p.drawRoundedRect(QRectF(16.0f, libY + 6.0f, 4.5f, 10.0f), 0.5, 0.5);
        p.drawRoundedRect(QRectF(21.5f, libY + 6.0f, 4.5f, 10.0f), 0.5, 0.5);

        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        p.setPen(UI::Theme::color(241, 245, 249));
        p.drawText(QRectF(30.0f, libY, contentW - 50.0f, libH), Qt::AlignVCenter | Qt::AlignLeft, UI::I18n::text("Library"));

        // Chevron down
        p.setPen(QPen(UI::Theme::color(148, 163, 184), 1.2));
        float chevX = libRect.right() - 14.0f;
        p.drawLine(QPointF(chevX - 3, libY + 10), QPointF(chevX, libY + 13));
        p.drawLine(QPointF(chevX, libY + 13), QPointF(chevX + 3, libY + 10));

        // (B) Formatting Toolbar: [- size +] | [B] [I] | [L] [C] [R] | 9 Color Swatches
        float fmtY = libY + libH + 4.0f;
        float fmtH = 24.0f;
        QRectF fmtRect(10.0f, fmtY, contentW, fmtH);
        p.setPen(QPen(UI::Theme::color(47, 59, 82), 1.0));
        p.setBrush(UI::Theme::color(24, 32, 47));
        p.drawRoundedRect(fmtRect, 4.0, 4.0);

        // 1. Font Size Control: [- 14 +]
        float curFmtX = 14.0f;
        QRectF decBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(decBtn, 2.0, 2.0);
        p.setPen(UI::Theme::color(203, 213, 225));
        p.drawText(decBtn, Qt::AlignCenter, UI::I18n::text("-"));

        curFmtX += 18.0f;
        QRectF szLbl(curFmtX, fmtY + 3.0f, 20.0f, 18.0f);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(UI::Theme::color(226, 232, 240));
        p.drawText(szLbl, Qt::AlignCenter, UI::I18n::text(QString::number(state.style.fontSize)));

        curFmtX += 22.0f;
        QRectF incBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(incBtn, 2.0, 2.0);
        p.setPen(UI::Theme::color(203, 213, 225));
        p.drawText(incBtn, Qt::AlignCenter, UI::I18n::text("+"));

        // Separator
        curFmtX += 20.0f;
        p.setPen(UI::Theme::color(51, 65, 85));
        p.drawLine(QPointF(curFmtX, fmtY + 4.0f), QPointF(curFmtX, fmtY + fmtH - 4.0f));
        curFmtX += 5.0f;

        // 2. Bold [B] & Italic [I]
        QRectF boldBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(state.style.isBold ? UI::Theme::color(226, 232, 240) : UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(boldBtn, 2.0, 2.0);
        p.setFont(makeNodeFont(8.0f, QFont::Bold));
        p.setPen(state.style.isBold ? UI::Theme::color(15, 23, 42) : UI::Theme::color(203, 213, 225));
        p.drawText(boldBtn, Qt::AlignCenter, UI::I18n::text("B"));

        curFmtX += 21.0f;
        QRectF italicBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(state.style.isItalic ? UI::Theme::color(226, 232, 240) : UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(italicBtn, 2.0, 2.0);
        QFont itF = makeNodeFont(8.0f);
        itF.setItalic(true);
        p.setFont(itF);
        p.setPen(state.style.isItalic ? UI::Theme::color(15, 23, 42) : UI::Theme::color(203, 213, 225));
        p.drawText(italicBtn, Qt::AlignCenter, UI::I18n::text("I"));

        // Separator
        curFmtX += 22.0f;
        p.setPen(UI::Theme::color(51, 65, 85));
        p.drawLine(QPointF(curFmtX, fmtY + 4.0f), QPointF(curFmtX, fmtY + fmtH - 4.0f));
        curFmtX += 5.0f;

        // 3. Alignment: [L] [C] [R]
        const char* aligns[] = {"left", "center", "right"};
        const char* alignGlyphs[] = {"≡", "≣", "≡"};
        for (int a = 0; a < 3; ++a) {
            bool selAlign = (state.style.textAlign == aligns[a]);
            QRectF alBtn(curFmtX, fmtY + 3.0f, 17.0f, 18.0f);
            p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
            p.setBrush(selAlign ? UI::Theme::color(56, 189, 248, 50) : UI::Theme::color(30, 41, 59));
            p.drawRoundedRect(alBtn, 2.0, 2.0);
            p.setFont(makeNodeFont(7.5f, selAlign ? QFont::Bold : QFont::Normal));
            p.setPen(selAlign ? UI::Theme::color(56, 189, 248) : UI::Theme::color(148, 163, 184));
            p.drawText(alBtn, Qt::AlignCenter, UI::I18n::text((a == 0 ? "L" : (a == 1 ? "C" : "R"))));
            curFmtX += 19.0f;
        }

        // Separator
        curFmtX += 2.0f;
        p.setPen(UI::Theme::color(51, 65, 85));
        p.drawLine(QPointF(curFmtX, fmtY + 4.0f), QPointF(curFmtX, fmtY + fmtH - 4.0f));
        curFmtX += 6.0f;

        // 4. Color Swatches (9 dots)
        static const std::vector<const char*> noteColors = {
            "#ffffff", "#9ca3af", "#ef4444", "#f97316", "#facc15",
            "#22d3ee", "#3b82f6", "#a855f7", "#10b981"
        };
        for (size_t c = 0; c < noteColors.size() && curFmtX + 12.0f <= fmtRect.right() - 2.0f; ++c) {
            bool selColor = (state.style.color == noteColors[c]);
            QRectF dotR(curFmtX, fmtY + 6.0f, 11.0f, 11.0f);
            p.setPen(selColor ? QPen(Qt::white, 1.5) : QPen(UI::Theme::color(51, 65, 85), 1.0));
            p.setBrush(QColor(noteColors[c]));
            p.drawEllipse(dotR);
            curFmtX += 14.0f;
        }

        // (C) Multiline Note Text Area
        renderNodeTextField(p, node, "content", textController);
    } else {
        // Render references gallery
        float refAreaY = tabY + tabH + 6.0f;
        float refAreaH = nh - refAreaY - 12.0f;
        QRectF refArea(12.0f, refAreaY, nw - 24.0f, refAreaH);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(15, 23, 42));
        p.drawRoundedRect(refArea, 6.0, 6.0);

        if (state.references.empty()) {
            p.setFont(makeNodeFont(8.0f, QFont::Normal));
            p.setPen(UI::Theme::color(100, 116, 139));
            p.drawText(refArea, Qt::AlignCenter, UI::I18n::text("No references added.\nDrop images or connect Sequence Prompts."));
        } else {
            float curRefY = refArea.top() + 6.0f;
            for (size_t i = 0; i < state.references.size() && curRefY + 38.0f <= refArea.bottom(); ++i) {
                const auto& item = state.references[i];
                QRectF rowR(refArea.left() + 6.0f, curRefY, refArea.width() - 12.0f, 36.0f);
                p.setPen(QPen(UI::Theme::color(47, 59, 82), 1.0));
                p.setBrush(UI::Theme::color(30, 41, 59));
                p.drawRoundedRect(rowR, 4.0, 4.0);

                QRectF imgR(rowR.left() + 4.0f, rowR.top() + 4.0f, 28.0f, 28.0f);
                if (!item.image.empty() && QFile::exists(QString::fromStdString(item.image))) {
                    QPixmap rpix(QString::fromStdString(item.image));
                    if (!rpix.isNull()) {
                        p.drawPixmap(imgR.toRect(), rpix.scaled(28, 28, Qt::KeepAspectRatio));
                    }
                } else {
                    p.setPen(QPen(UI::Theme::color(71, 85, 105), 1.0));
                    p.setBrush(UI::Theme::color(15, 23, 42));
                    p.drawRect(imgR);
                }

                p.setFont(makeNodeFont(7.5f, QFont::Normal));
                p.setPen(UI::Theme::color(226, 232, 240));
                p.drawText(QRectF(imgR.right() + 8.0f, rowR.top(), rowR.width() - 44.0f, rowR.height()), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(item.caption.empty() ? "(untitled)" : item.caption));
                curRefY += 40.0f;
            }
        }
    }
}

void paintRerouteDot(const NodePaintContext& context) {
    auto& p = context.painter;
    const float nw = context.width;
    const float nh = context.height;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QRectF dotRect(4.0f, 4.0f, nw - 8.0f, nh - 8.0f);
    QRadialGradient grad(dotRect.center(), dotRect.width() * 0.5f);
    grad.setColorAt(0.0, UI::Theme::color(99, 102, 241, 240));
    grad.setColorAt(0.7, UI::Theme::color(79, 70, 229, 220));
    grad.setColorAt(1.0, UI::Theme::color(49, 46, 129, 200));
    p.setBrush(grad);
    p.setPen(QPen(UI::Theme::color(165, 180, 252), 1.5));
    p.drawEllipse(dotRect);
    p.restore();
}

void paintVideoPromptProcessor(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;

    renderNodeTextField(p, node, "content", textController);
    renderNodeTextField(p, node, "instructions", textController);
}

void paintDefault(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;

    renderNodeTextField(p, node, "content", textController);
}

} // namespace Rendering::Nodes
