#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "core/text/TextNodeStates.h"
#include <QFile>

namespace Rendering::Nodes {

void paintTextInput(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;

    // Library dropdown pill bar
    // Separate Library Dropdown Button (left) and 3 Action Buttons (right)
    float btnW = 24.0f;
    float btnGap = 4.0f;
    float rightButtonsW = 3 * btnW + 2 * btnGap;
    float libW = std::max(80.0f, contentW - rightButtonsW - 8.0f);
    float libH = 26.0f;

    // 1. Library Dropdown Button
    QRectF libRect(10, contentY, libW, libH);
    p.setPen(QPen(QColor(47, 59, 82), 1.0));
    p.setBrush(QColor(29, 39, 56));
    p.drawRoundedRect(libRect, 4.0, 4.0);

    // Book Icon
    p.setPen(QPen(QColor(56, 189, 248), 1.3));
    p.drawRoundedRect(QRectF(16, contentY + 7, 5, 11), 0.5, 0.5);
    p.drawRoundedRect(QRectF(22, contentY + 7, 5, 11), 0.5, 0.5);

    p.setFont(makeNodeFont(8.5f, QFont::DemiBold));
    p.setPen(QColor(241, 245, 249));
    p.drawText(QRectF(32, contentY, libW - 48, libH), Qt::AlignVCenter | Qt::AlignLeft, "Library");

    // Chevron down at right of Library button
    p.setPen(QPen(QColor(148, 163, 184), 1.2));
    float chevX = libRect.right() - 14.0f;
    p.drawLine(QPointF(chevX - 3, contentY + 11), QPointF(chevX, contentY + 14));
    p.drawLine(QPointF(chevX, contentY + 14), QPointF(chevX + 3, contentY + 11));

    // 2. Three Separate Action Buttons: [+] [🗘] [🎤]
    float btnStartX = 10 + contentW - rightButtonsW;

    // (1) [+] Add to Library
    QRectF plusBtn(btnStartX, contentY, btnW, libH);
    p.setPen(QPen(QColor(47, 59, 82), 1.0));
    p.setBrush(QColor(29, 39, 56));
    p.drawRoundedRect(plusBtn, 4.0, 4.0);
    p.setPen(QPen(QColor(203, 213, 225), 1.3));
    float pcx = plusBtn.center().x();
    float pcy = plusBtn.center().y();
    p.drawLine(QPointF(pcx - 4, pcy), QPointF(pcx + 4, pcy));
    p.drawLine(QPointF(pcx, pcy - 4), QPointF(pcx, pcy + 4));

    // (2) [🗘] Shuffle / Random
    QRectF randBtn(plusBtn.right() + btnGap, contentY, btnW, libH);
    p.setPen(QPen(QColor(47, 59, 82), 1.0));
    p.setBrush(QColor(29, 39, 56));
    p.drawRoundedRect(randBtn, 4.0, 4.0);
    p.setPen(QPen(QColor(203, 213, 225), 1.3));
    float rcx = randBtn.center().x();
    float rcy = randBtn.center().y();
    p.drawArc(QRectF(rcx - 4, rcy - 4, 8, 8), 45 * 16, 270 * 16);
    p.drawLine(QPointF(rcx + 2, rcy - 4), QPointF(rcx + 4, rcy - 2));

    // (3) [🎤] Dictate / Mic
    QRectF micBtn(randBtn.right() + btnGap, contentY, btnW, libH);
    p.setPen(QPen(QColor(47, 59, 82), 1.0));
    p.setBrush(QColor(29, 39, 56));
    p.drawRoundedRect(micBtn, 4.0, 4.0);
    p.setPen(QPen(QColor(203, 213, 225), 1.3));
    float mcx = micBtn.center().x();
    float mcy = micBtn.center().y();
    p.drawRoundedRect(QRectF(mcx - 2.5, mcy - 5, 5, 7), 1.5, 1.5);
    p.drawLine(QPointF(mcx, mcy + 3), QPointF(mcx, mcy + 6));
    p.drawLine(QPointF(mcx - 3, mcy + 6), QPointF(mcx + 3, mcy + 6));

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
    p.setBrush(isNoteActive ? QColor(8, 145, 178) : QColor(30, 41, 59));
    p.drawRoundedRect(noteTabRect, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f, isNoteActive ? QFont::Bold : QFont::Normal));
    p.setPen(isNoteActive ? Qt::white : QColor(148, 163, 184));
    p.drawText(noteTabRect, Qt::AlignCenter, "📝 Note");

    // 2. References Tab button
    p.setPen(Qt::NoPen);
    p.setBrush(!isNoteActive ? QColor(8, 145, 178) : QColor(30, 41, 59));
    p.drawRoundedRect(refTabRect, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f, !isNoteActive ? QFont::Bold : QFont::Normal));
    p.setPen(!isNoteActive ? Qt::white : QColor(148, 163, 184));
    p.drawText(refTabRect, Qt::AlignCenter, QString("🖼️ References (%1)").arg(state.references.size()));

    if (isNoteActive) {
        // (A) Library Dropdown Pill Bar
        float libY = tabY + tabH + 4.0f;
        float libH = 24.0f;
        QRectF libRect(10.0f, libY, contentW, libH);
        p.setPen(QPen(QColor(47, 59, 82), 1.0));
        p.setBrush(QColor(29, 39, 56));
        p.drawRoundedRect(libRect, 4.0, 4.0);

        // Book icon
        p.setPen(QPen(QColor(56, 189, 248), 1.3));
        p.drawRoundedRect(QRectF(16.0f, libY + 6.0f, 4.5f, 10.0f), 0.5, 0.5);
        p.drawRoundedRect(QRectF(21.5f, libY + 6.0f, 4.5f, 10.0f), 0.5, 0.5);

        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        p.setPen(QColor(241, 245, 249));
        p.drawText(QRectF(30.0f, libY, contentW - 50.0f, libH), Qt::AlignVCenter | Qt::AlignLeft, "Library");

        // Chevron down
        p.setPen(QPen(QColor(148, 163, 184), 1.2));
        float chevX = libRect.right() - 14.0f;
        p.drawLine(QPointF(chevX - 3, libY + 10), QPointF(chevX, libY + 13));
        p.drawLine(QPointF(chevX, libY + 13), QPointF(chevX + 3, libY + 10));

        // (B) Formatting Toolbar: [- size +] | [B] [I] | [L] [C] [R] | 9 Color Swatches
        float fmtY = libY + libH + 4.0f;
        float fmtH = 24.0f;
        QRectF fmtRect(10.0f, fmtY, contentW, fmtH);
        p.setPen(QPen(QColor(47, 59, 82), 1.0));
        p.setBrush(QColor(24, 32, 47));
        p.drawRoundedRect(fmtRect, 4.0, 4.0);

        // 1. Font Size Control: [- 14 +]
        float curFmtX = 14.0f;
        QRectF decBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(30, 41, 59));
        p.drawRoundedRect(decBtn, 2.0, 2.0);
        p.setPen(QColor(203, 213, 225));
        p.drawText(decBtn, Qt::AlignCenter, "-");

        curFmtX += 18.0f;
        QRectF szLbl(curFmtX, fmtY + 3.0f, 20.0f, 18.0f);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(QColor(226, 232, 240));
        p.drawText(szLbl, Qt::AlignCenter, QString::number(state.style.fontSize));

        curFmtX += 22.0f;
        QRectF incBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(30, 41, 59));
        p.drawRoundedRect(incBtn, 2.0, 2.0);
        p.setPen(QColor(203, 213, 225));
        p.drawText(incBtn, Qt::AlignCenter, "+");

        // Separator
        curFmtX += 20.0f;
        p.setPen(QColor(51, 65, 85));
        p.drawLine(QPointF(curFmtX, fmtY + 4.0f), QPointF(curFmtX, fmtY + fmtH - 4.0f));
        curFmtX += 5.0f;

        // 2. Bold [B] & Italic [I]
        QRectF boldBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(state.style.isBold ? QColor(226, 232, 240) : QColor(30, 41, 59));
        p.drawRoundedRect(boldBtn, 2.0, 2.0);
        p.setFont(makeNodeFont(8.0f, QFont::Bold));
        p.setPen(state.style.isBold ? QColor(15, 23, 42) : QColor(203, 213, 225));
        p.drawText(boldBtn, Qt::AlignCenter, "B");

        curFmtX += 21.0f;
        QRectF italicBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(state.style.isItalic ? QColor(226, 232, 240) : QColor(30, 41, 59));
        p.drawRoundedRect(italicBtn, 2.0, 2.0);
        QFont itF = makeNodeFont(8.0f);
        itF.setItalic(true);
        p.setFont(itF);
        p.setPen(state.style.isItalic ? QColor(15, 23, 42) : QColor(203, 213, 225));
        p.drawText(italicBtn, Qt::AlignCenter, "I");

        // Separator
        curFmtX += 22.0f;
        p.setPen(QColor(51, 65, 85));
        p.drawLine(QPointF(curFmtX, fmtY + 4.0f), QPointF(curFmtX, fmtY + fmtH - 4.0f));
        curFmtX += 5.0f;

        // 3. Alignment: [L] [C] [R]
        const char* aligns[] = {"left", "center", "right"};
        const char* alignGlyphs[] = {"≡", "≣", "≡"};
        for (int a = 0; a < 3; ++a) {
            bool selAlign = (state.style.textAlign == aligns[a]);
            QRectF alBtn(curFmtX, fmtY + 3.0f, 17.0f, 18.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(selAlign ? QColor(56, 189, 248, 50) : QColor(30, 41, 59));
            p.drawRoundedRect(alBtn, 2.0, 2.0);
            p.setFont(makeNodeFont(7.5f, selAlign ? QFont::Bold : QFont::Normal));
            p.setPen(selAlign ? QColor(56, 189, 248) : QColor(148, 163, 184));
            p.drawText(alBtn, Qt::AlignCenter, (a == 0 ? "L" : (a == 1 ? "C" : "R")));
            curFmtX += 19.0f;
        }

        // Separator
        curFmtX += 2.0f;
        p.setPen(QColor(51, 65, 85));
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
            p.setPen(selColor ? QPen(Qt::white, 1.5) : QPen(QColor(51, 65, 85), 1.0));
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
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(15, 23, 42));
        p.drawRoundedRect(refArea, 6.0, 6.0);

        if (state.references.empty()) {
            p.setFont(makeNodeFont(8.0f, QFont::Normal));
            p.setPen(QColor(100, 116, 139));
            p.drawText(refArea, Qt::AlignCenter, "No references added.\nDrop images or connect Sequence Prompts.");
        } else {
            float curRefY = refArea.top() + 6.0f;
            for (size_t i = 0; i < state.references.size() && curRefY + 38.0f <= refArea.bottom(); ++i) {
                const auto& item = state.references[i];
                QRectF rowR(refArea.left() + 6.0f, curRefY, refArea.width() - 12.0f, 36.0f);
                p.setPen(QPen(QColor(47, 59, 82), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(rowR, 4.0, 4.0);

                QRectF imgR(rowR.left() + 4.0f, rowR.top() + 4.0f, 28.0f, 28.0f);
                if (!item.image.empty() && QFile::exists(QString::fromStdString(item.image))) {
                    QPixmap rpix(QString::fromStdString(item.image));
                    if (!rpix.isNull()) {
                        p.drawPixmap(imgR.toRect(), rpix.scaled(28, 28, Qt::KeepAspectRatio));
                    }
                } else {
                    p.setPen(QPen(QColor(71, 85, 105), 1.0));
                    p.setBrush(QColor(15, 23, 42));
                    p.drawRect(imgR);
                }

                p.setFont(makeNodeFont(7.5f, QFont::Normal));
                p.setPen(QColor(226, 232, 240));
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
    grad.setColorAt(0.0, QColor(99, 102, 241, 240));
    grad.setColorAt(0.7, QColor(79, 70, 229, 220));
    grad.setColorAt(1.0, QColor(49, 46, 129, 200));
    p.setBrush(grad);
    p.setPen(QPen(QColor(165, 180, 252), 1.5));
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
