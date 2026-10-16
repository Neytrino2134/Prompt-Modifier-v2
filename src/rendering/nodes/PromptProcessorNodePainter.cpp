#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "canvas/NodeLayout.h"
#include "core/text/TextNodeStates.h"
#include <QFile>

namespace Rendering::Nodes {

void paintPromptProcessor(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto *textController = context.textController;
    const float nw = context.width;
    const float nh = context.height;

    auto state = Core::Text::PromptProcessorNodeState::fromNode(node);
    auto fields = Canvas::NodeLayout::getTextFields(node);
    QRectF inputRect, outputRect;
    for (const auto &f : fields) {
        if (f.fieldKey == "content")
            inputRect = f.bounds;
        else if (f.fieldKey == "instructions")
            outputRect = f.bounds;
    }

    // Input section label and action buttons
    QRectF inLabelRect(12.0f, inputRect.top() - 18.0f, nw - 70.0f, 16.0f);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(inLabelRect, Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("INPUT PROMPTS"));

    // Random word button: [🎲]
    QRectF randomBtnRect(nw - 54.0f, inputRect.top() - 19.0f, 18.0f, 18.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(randomBtnRect, 3.0, 3.0);
    p.setFont(makeNodeFont(8.0f, QFont::Normal));
    p.setPen(Qt::white);
    p.drawText(randomBtnRect, Qt::AlignCenter, UI::I18n::text("🎲"));

    // Paste button: [📋]
    QRectF pasteBtnRect(nw - 32.0f, inputRect.top() - 19.0f, 18.0f, 18.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(pasteBtnRect, 3.0, 3.0);
    p.drawText(pasteBtnRect, Qt::AlignCenter, UI::I18n::text("📋"));

    // Render input text field
    renderNodeTextField(p, node, "content", textController);

    // Output section label and action buttons
    QRectF outLabelRect(12.0f, outputRect.top() - 18.0f, nw - 70.0f, 16.0f);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(outLabelRect, Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("ENHANCED RESULT"));

    // Copy button: [📋]
    QRectF copyBtnRect(nw - 54.0f, outputRect.top() - 19.0f, 18.0f, 18.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
    p.setFont(makeNodeFont(8.0f, QFont::Normal));
    p.setPen(Qt::white);
    p.drawText(copyBtnRect, Qt::AlignCenter, UI::I18n::text("📋"));

    // Save to Library button: [💾]
    QRectF saveBtnRect(nw - 32.0f, outputRect.top() - 19.0f, 18.0f, 18.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(saveBtnRect, 3.0, 3.0);
    p.drawText(saveBtnRect, Qt::AlignCenter, UI::I18n::text("💾"));

    // Render output text field
    renderNodeTextField(p, node, "instructions", textController);

    // Checkboxes row: Safe Prompt and Technical Details
    float chkY = outputRect.bottom() + 6.0f;
    QRectF safeChkRect(12.0f, chkY, 14.0f, 14.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(state.safePrompt ? UI::Theme::color(16, 185, 129) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(safeChkRect, 3.0, 3.0);
    if (state.safePrompt) {
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(safeChkRect, Qt::AlignCenter, UI::I18n::text("✓"));
    }
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(UI::Theme::color(203, 213, 225));
    p.drawText(QRectF(30.0f, chkY - 1.0f, 85.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("Safe Prompt"));

    QRectF techChkRect(125.0f, chkY, 14.0f, 14.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(state.technicalPrompt ? UI::Theme::color(99, 102, 241) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(techChkRect, 3.0, 3.0);
    if (state.technicalPrompt) {
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(techChkRect, Qt::AlignCenter, UI::I18n::text("✓"));
    }
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(UI::Theme::color(203, 213, 225));
    p.drawText(QRectF(143.0f, chkY - 1.0f, 100.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("Technical Details"));

    // Bottom Action Bar:
    float barY = nh - 42.0f;
    float barH = 32.0f;

    // Flash / Pro model toggle
    QRectF modelRect(12.0f, barY, 80.0f, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(modelRect, 5.0, 5.0);

    bool isFlash = (state.model == "flash" || state.model.find("flash") != std::string::npos);
    QRectF flashPill(modelRect.left() + 2.0f, modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f,
                     barH - 4.0f);
    QRectF proPill(flashPill.right(), modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f, barH - 4.0f);

    p.setPen(Qt::NoPen);
    if (isFlash) {
        p.setBrush(UI::Theme::color(99, 102, 241));
        p.drawRoundedRect(flashPill, 3.0, 3.0);
    } else {
        p.setBrush(UI::Theme::color(139, 92, 246));
        p.drawRoundedRect(proPill, 3.0, 3.0);
    }
    p.setFont(makeNodeFont(7.0f, isFlash ? QFont::Bold : QFont::Normal));
    p.setPen(isFlash ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(flashPill, Qt::AlignCenter, UI::I18n::text("Flash"));

    p.setFont(makeNodeFont(7.0f, !isFlash ? QFont::Bold : QFont::Normal));
    p.setPen(!isFlash ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(proPill, Qt::AlignCenter, UI::I18n::text("Pro"));

    // Enhance button
    float chainBtnW = 32.0f;
    float enhBtnX = modelRect.right() + 6.0f;
    float enhBtnW = nw - enhBtnX - chainBtnW - 18.0f;
    QRectF enhBtnRect(enhBtnX, barY, enhBtnW, barH);

    bool isBusy = (node.getProperty("is_enhancing", "false") == "true");
    p.setPen(Qt::NoPen);
    p.setBrush(isBusy ? UI::Theme::color(71, 85, 105) : UI::Theme::color(99, 102, 241));
    p.drawRoundedRect(enhBtnRect, 5.0, 5.0);
    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(enhBtnRect, Qt::AlignCenter, UI::I18n::text(isBusy ? "⏳ Enhancing..." : "✨ Enhance Prompt"));

    // Chain forward button
    QRectF chainBtnRect(nw - chainBtnW - 12.0f, barY, chainBtnW, barH);
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(2, 132, 199));
    p.drawRoundedRect(chainBtnRect, 5.0, 5.0);
    p.setFont(makeNodeFont(10.0f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(chainBtnRect, Qt::AlignCenter, UI::I18n::text("➔"));
}

void paintTranslator(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto *textController = context.textController;
    const float nw = context.width;

    auto state = Core::Text::TranslatorNodeState::fromNode(node);
    auto fields = Canvas::NodeLayout::getTextFields(node);
    QRectF inputRect, outputRect;
    for (const auto &f : fields) {
        if (f.fieldKey == "content")
            inputRect = f.bounds;
        else if (f.fieldKey == "translated_text")
            outputRect = f.bounds;
    }

    // Top action bar (y = 40, h = 28)
    float barY = 40.0f;
    float barH = 28.0f;

    // Target language dropdown pill
    const auto *langInfo = Core::Text::TranslatorNodeState::findLanguage(state.targetLanguage);
    QString langLabel =
        langInfo ? QString("%1 %2 ▾").arg(QString::fromStdString(langInfo->flag),
                                          QString::fromStdString(langInfo->code.substr(0, 2)).toUpper())
                 : QString::fromStdString(state.targetLanguage).toUpper() + " ▾";
    QRectF langRect(12.0f, barY, 82.0f, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(langRect, 5.0, 5.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(langRect, Qt::AlignCenter, UI::I18n::text(langLabel));

    // Model toggle: Flash / Pro
    QRectF modelRect(langRect.right() + 6.0f, barY, 80.0f, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(modelRect, 5.0, 5.0);

    bool isFlash = (state.model == "flash" || state.model.find("flash") != std::string::npos);
    QRectF flashPill(modelRect.left() + 2.0f, modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f,
                     barH - 4.0f);
    QRectF proPill(flashPill.right(), modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f, barH - 4.0f);

    p.setPen(Qt::NoPen);
    p.setBrush(isFlash ? UI::Theme::color(37, 99, 235) : UI::Theme::color(139, 92, 246));
    p.drawRoundedRect(isFlash ? flashPill : proPill, 3.0, 3.0);

    p.setFont(makeNodeFont(7.0f, isFlash ? QFont::Bold : QFont::Normal));
    p.setPen(isFlash ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(flashPill, Qt::AlignCenter, UI::I18n::text("Flash"));

    p.setFont(makeNodeFont(7.0f, !isFlash ? QFont::Bold : QFont::Normal));
    p.setPen(!isFlash ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(proPill, Qt::AlignCenter, UI::I18n::text("Pro"));

    // Paste button [📋]
    QRectF pasteBtnRect(modelRect.right() + 6.0f, barY, 28.0f, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(pasteBtnRect, 5.0, 5.0);
    p.setFont(makeNodeFont(8.0f, QFont::Normal));
    p.setPen(Qt::white);
    p.drawText(pasteBtnRect, Qt::AlignCenter, UI::I18n::text("📋"));

    // Translate button
    float transBtnX = pasteBtnRect.right() + 6.0f;
    float transBtnW = nw - transBtnX - 12.0f;
    QRectF transBtnRect(transBtnX, barY, transBtnW, barH);

    bool isBusy = (node.getProperty("is_translating", "false") == "true");
    p.setPen(Qt::NoPen);
    p.setBrush(isBusy ? UI::Theme::color(71, 85, 105) : UI::Theme::color(37, 99, 235));
    p.drawRoundedRect(transBtnRect, 5.0, 5.0);
    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(transBtnRect, Qt::AlignCenter, UI::I18n::text(isBusy ? "⏳ Translating..." : "🌐 Translate"));

    // Source section label and clear button
    QRectF inLabelRect(12.0f, inputRect.top() - 18.0f, nw - 50.0f, 16.0f);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(inLabelRect, Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("SOURCE TEXT"));

    // Clear button [✖]
    QRectF clearBtnRect(nw - 30.0f, inputRect.top() - 18.0f, 18.0f, 18.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(clearBtnRect, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(UI::Theme::color(203, 213, 225));
    p.drawText(clearBtnRect, Qt::AlignCenter, UI::I18n::text("✖"));

    // Render source text field
    renderNodeTextField(p, node, "content", textController);

    // Output section label and copy button
    QRectF outLabelRect(12.0f, outputRect.top() - 18.0f, nw - 50.0f, 16.0f);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(outLabelRect, Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("TRANSLATED TEXT"));

    // Copy button [📋]
    QRectF copyBtnRect(nw - 30.0f, outputRect.top() - 18.0f, 18.0f, 18.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
    p.setFont(makeNodeFont(8.0f, QFont::Normal));
    p.setPen(Qt::white);
    p.drawText(copyBtnRect, Qt::AlignCenter, UI::I18n::text("📋"));

    // Render output text field
    renderNodeTextField(p, node, "translated_text", textController);
}

} // namespace Rendering::Nodes
