#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "ImageEditorPaintSupport.h"
namespace Rendering::Nodes {
void paintEditorOutputToolbar(const ImageEditorPaintContext &state) {
    auto &p = state.p;
    const auto &node = state.node;
    const float rightX = state.rightX;
    const float rightW = state.rightW;
    const float contentY = state.contentY;
    // ==========================================
    // RIGHT PANE (OUTPUT PANEL & CONTROLS)
    // ==========================================
    // 1. Output Images Header Bar
    float outHdrY = contentY;
    float outHdrH = 26.0f;
    QRectF outHdr(rightX, outHdrY, rightW, outHdrH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(outHdr, 4.0, 4.0);

    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(UI::Theme::color(241, 245, 249));
    p.drawText(QRectF(rightX + 8.0f, outHdrY, 110.0f, outHdrH), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("Output Images"));

    // Count pills: Total: 12  Done: 0  Selected: 12
    const auto &outImgs = node.getEditorOutputImages();
    int totalFrames = Canvas::EditorCanvasPaging::outputCount(node);
    int doneCount = 0;
    for (int i=0;i<std::min(totalFrames,int(outImgs.size()));++i) {
        const auto& oi=outImgs[i];
        if (!oi.empty() && QFile::exists(QString::fromStdString(oi)))
            doneCount++;
    }
    int selCount = 0;
    for (int i = 0; i < totalFrames; ++i) {
        if (node.isEditorOutputChecked(i))
            selCount++;
    }

    p.setFont(makeNodeFont(7.5f));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(QRectF(rightX + 120.0f, outHdrY, 220.0f, outHdrH), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text(QString("Total: %1   Done: %2   Selected: %3").arg(totalFrames).arg(doneCount).arg(selCount)));

    state.drawPage(rightX + 340, outHdrY, true);

    // Clear state pill on right
    QRectF clearStatePill=state.layout.clearOutputs();
    p.setPen(QPen(UI::Theme::color(71, 85, 105), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(clearStatePill, 3.0, 3.0);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(203, 213, 225));
    state.iconButton(clearStatePill,UI::IconType::ClearCacheBroom,66);
    const UI::IconType selectionIcons[]={UI::IconType::Grid2x2,UI::IconType::WinClose,UI::IconType::ResetCanvasLoop};
    for(int i=0;i<3;++i)state.iconButton(state.layout.selectionButton(true,i),selectionIcons[i],83+i);

    // 2. Toolbar (Range selector & action buttons)
    float toolY = outHdrY + outHdrH + 6.0f;
    float toolH = 28.0f;
    QRectF toolRect(rightX, toolY, rightW, toolH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85, 120), 1.0));
    p.setBrush(UI::Theme::color(24, 32, 47));
    p.drawRoundedRect(toolRect, 4.0, 4.0);

    // Left side: Range [ 1 ⇅ ] - [ 12 ⇅ ] [ < > ] [✓]
    float rX = rightX + 6.0f;
    QRectF rBox1(rX, toolY + 3.0f, 44.0f, 22.0f);
    p.setPen(QPen(UI::Theme::color(71, 85, 105), 1.0));
    p.setBrush(UI::Theme::color(15, 21, 32));
    p.drawRoundedRect(rBox1, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(241, 245, 249));
    p.drawText(rBox1, Qt::AlignCenter, UI::I18n::text(QString("%1 ⇅").arg(node.getEditorRangeStart())));

    rX += 48.0f;
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(QRectF(rX, toolY, 12.0f, toolH), Qt::AlignCenter, UI::I18n::text("-"));
    rX += 16.0f;

    QRectF rBox2(rX, toolY + 3.0f, 44.0f, 22.0f);
    p.setPen(QPen(UI::Theme::color(71, 85, 105), 1.0));
    p.setBrush(UI::Theme::color(15, 21, 32));
    p.drawRoundedRect(rBox2, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(241, 245, 249));
    p.drawText(rBox2, Qt::AlignCenter, UI::I18n::text(QString("%1 ⇅").arg(node.getEditorRangeEnd())));

    rX += 48.0f;
    // Quick Range apply check
    QRectF rApply(rX, toolY + 3.0f, 22.0f, 22.0f);
    p.setPen(QPen(UI::Theme::color(13, 148, 136), 1.0));
    p.setBrush(UI::Theme::color(19, 78, 74, 180));
    p.drawRoundedRect(rApply, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(45, 212, 191));
    p.drawText(rApply, Qt::AlignCenter, UI::I18n::text("✓"));

    // Right side Action Buttons: [✓] [⊘] [⇄] [▶] [⬇] [📁] [🗑️] [🔄]
    struct ToolAction {
        QString label;
        QColor bg;
        QColor fg;
    };
    std::vector<ToolAction> tActions = {
        {"✓", UI::Theme::color(30, 41, 59), UI::Theme::color(241, 245, 249)},        // Select all
        {"⊘", UI::Theme::color(30, 41, 59), UI::Theme::color(148, 163, 184)},        // Deselect all
        {"⇄", UI::Theme::color(30, 41, 59), UI::Theme::color(241, 245, 249)},        // Invert selection
        {"▶", UI::Theme::color(16, 185, 129, 180), UI::Theme::color(255, 255, 255)}, // Run
        {"⬇", UI::Theme::color(30, 41, 59), UI::Theme::color(241, 245, 249)},        // Download selected
        {"📦", UI::Theme::color(30, 41, 59), UI::Theme::color(241, 245, 249)},       // Export ZIP
        {"📝", UI::Theme::color(30, 41, 59), UI::Theme::color(241, 245, 249)},       // Send to Note
        {"🔄", UI::Theme::color(30, 41, 59), UI::Theme::color(241, 245, 249)}        // Sync Prompts / Refresh
    };

    float tBtnW = 24.0f;
    float tBtnGap = 4.0f;
    float tStartX = rightX + rightW - (tActions.size() * (tBtnW + tBtnGap)) - 4.0f;
    for (size_t i = 0; i < tActions.size(); ++i) {
        QRectF btnR(tStartX + i * (tBtnW + tBtnGap), toolY + 2.0f, tBtnW, 24.0f);
        p.setPen(Qt::NoPen);
        p.setBrush(node.getHoveredEditorControl() == 40 + int(i) ? UI::Theme::color(29, 77, 101) : tActions[i].bg);
        p.drawRoundedRect(btnR, 3.0, 3.0);
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(tActions[i].fg);
        const UI::IconType icons[]={UI::IconType::Grid2x2,UI::IconType::WinClose,UI::IconType::ResetCanvasLoop,UI::IconType::VideoPlay,UI::IconType::Save,UI::IconType::ArchiveBox,UI::IconType::Document,UI::IconType::ReloadArrow};state.icon(btnR,icons[i],tActions[i].fg);
    }
}
} // namespace Rendering::Nodes
