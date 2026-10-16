#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "canvas/NodeLayout.h"
#include "core/text/TextNodeStates.h"
#include <QFile>

namespace Rendering::Nodes {

void paintPromptAnalyzer(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto *textController = context.textController;
    const float nw = context.width;
    const float nh = context.height;

    auto state = Core::Text::PromptAnalyzerNodeState::fromNode(node);
    auto fields = Canvas::NodeLayout::getTextFields(node);

    const char *titles[] = {"ENVIRONMENT", "CHARACTERS", "ACTION", "EMOTION", "STYLE"};
    const char *keys[] = {"environment", "characters", "action", "emotion", "style"};

    for (size_t i = 0; i < 5 && i < fields.size(); ++i) {
        const auto &f = fields[i];
        QRectF labelRect(12.0f, f.bounds.top() - 17.0f, nw - 64.0f, 15.0f);
        p.setFont(makeNodeFont(7.0f, QFont::Bold));
        p.setPen(UI::Theme::color(148, 163, 184));
        p.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text(titles[i]));

        // Copy button [📋]
        QRectF copyBtnRect(nw - 48.0f, f.bounds.top() - 17.0f, 16.0f, 15.0f);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
        p.setFont(makeNodeFont(7.5f, QFont::Normal));
        p.setPen(Qt::white);
        p.drawText(copyBtnRect, Qt::AlignCenter, UI::I18n::text("📋"));

        // Save button [💾]
        QRectF saveBtnRect(nw - 28.0f, f.bounds.top() - 17.0f, 16.0f, 15.0f);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(saveBtnRect, 3.0, 3.0);
        p.drawText(saveBtnRect, Qt::AlignCenter, UI::I18n::text("💾"));

        renderNodeTextField(p, node, keys[i], textController);
    }

    // Soft Prompt Checkbox
    float chkY = nh - 68.0f;
    QRectF softChkRect(12.0f, chkY, 14.0f, 14.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(state.softPrompt ? UI::Theme::color(139, 92, 246) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(softChkRect, 3.0, 3.0);
    if (state.softPrompt) {
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(softChkRect, Qt::AlignCenter, UI::I18n::text("✓"));
    }
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(UI::Theme::color(203, 213, 225));
    p.drawText(QRectF(30.0f, chkY - 1.0f, 180.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("Soft Prompt (Мягкий промпт)"));

    // Bottom Analyze Button
    float btnY = nh - 42.0f;
    float btnH = 32.0f;
    QRectF anzBtnRect(12.0f, btnY, nw - 24.0f, btnH);

    bool isBusy = (node.getProperty("is_analyzing", "false") == "true");
    p.setPen(Qt::NoPen);
    p.setBrush(isBusy ? UI::Theme::color(71, 85, 105) : UI::Theme::color(139, 92, 246));
    p.drawRoundedRect(anzBtnRect, 5.0, 5.0);
    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(anzBtnRect, Qt::AlignCenter, UI::I18n::text(isBusy ? "⏳ Analyzing..." : "🔍 Analyze Prompt"));
}

void paintImageAnalyzer(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto *textController = context.textController;
    const float nw = context.width;
    const float nh = context.height;
    const float contentY = context.contentY;

    auto state = Core::Text::ImageAnalyzerNodeState::fromNode(node);
    auto fields = Canvas::NodeLayout::getTextFields(node);
    QRectF descRect;
    for (const auto &f : fields) {
        if (f.fieldKey == "content")
            descRect = f.bounds;
    }

    // Image Preview Slot (top)
    float imgY = contentY;
    float imgH = 130.0f;
    QRectF imgBox(12.0f, imgY, nw - 24.0f, imgH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(24, 32, 47));
    p.drawRoundedRect(imgBox, 6.0, 6.0);

    // Draw image if available
    bool hasImage = false;
    std::string imgPath = state.imagePath.empty() ? node.getImagePathA() : state.imagePath;
    if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
        QPixmap pix(QString::fromStdString(imgPath));
        if (!pix.isNull()) {
            hasImage = true;
            QPixmap scaled =
                pix.scaled(imgBox.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QRectF drawRect(imgBox.left() + (imgBox.width() - scaled.width()) * 0.5f,
                            imgBox.top() + (imgBox.height() - scaled.height()) * 0.5f, scaled.width(),
                            scaled.height());
            p.drawPixmap(drawRect.topLeft(), scaled);
        }
    }

    if (!hasImage) {
        p.setFont(makeNodeFont(8.0f, QFont::Normal));
        p.setPen(UI::Theme::color(148, 163, 184));
        p.drawText(imgBox, Qt::AlignCenter, UI::I18n::text("📷 Click or drop image here"));
    } else {
        // Overlay hover buttons for copy and clear
        QRectF copyImgBtn(imgBox.right() - 44.0f, imgBox.top() + 6.0f, 18.0f, 18.0f);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(15, 23, 42, 200));
        p.drawRoundedRect(copyImgBtn, 3.0, 3.0);
        p.setFont(makeNodeFont(7.5f, QFont::Normal));
        p.setPen(Qt::white);
        p.drawText(copyImgBtn, Qt::AlignCenter, UI::I18n::text("📋"));

        QRectF clearImgBtn(imgBox.right() - 22.0f, imgBox.top() + 6.0f, 18.0f, 18.0f);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(15, 23, 42, 200));
        p.drawRoundedRect(clearImgBtn, 3.0, 3.0);
        p.drawText(clearImgBtn, Qt::AlignCenter, UI::I18n::text("✖"));
    }

    // Action Buttons under Image
    float btnRowY = imgBox.bottom() + 6.0f;
    float btnRowH = 26.0f;
    float btnW = (nw - 30.0f) * 0.5f;

    QRectF anzBtnRect(12.0f, btnRowY, btnW, btnRowH);
    bool isBusy = (node.getProperty("is_analyzing", "false") == "true");
    p.setPen(Qt::NoPen);
    p.setBrush(isBusy ? UI::Theme::color(71, 85, 105) : UI::Theme::color(217, 119, 6));
    p.drawRoundedRect(anzBtnRect, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(anzBtnRect, Qt::AlignCenter, UI::I18n::text(isBusy ? "⏳ Analyzing..." : "🔍 Analyze Image"));

    QRectF ocrBtnRect(anzBtnRect.right() + 6.0f, btnRowY, btnW, btnRowH);
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(67, 56, 202));
    p.drawRoundedRect(ocrBtnRect, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(ocrBtnRect, Qt::AlignCenter, UI::I18n::text("📝 Image to Text"));

    // Prompt Label & Actions
    QRectF descLabelRect(12.0f, descRect.top() - 17.0f, nw - 64.0f, 15.0f);
    p.setFont(makeNodeFont(7.0f, QFont::Bold));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(descLabelRect, Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("PROMPT DESCRIPTION"));

    // Copy button [📋]
    QRectF copyBtnRect(nw - 48.0f, descRect.top() - 17.0f, 16.0f, 15.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(Qt::white);
    p.drawText(copyBtnRect, Qt::AlignCenter, UI::I18n::text("📋"));

    // Save button [💾]
    QRectF saveBtnRect(nw - 28.0f, descRect.top() - 17.0f, 16.0f, 15.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(saveBtnRect, 3.0, 3.0);
    p.drawText(saveBtnRect, Qt::AlignCenter, UI::I18n::text("💾"));

    renderNodeTextField(p, node, "content", textController);

    // Soft Prompt Checkbox
    float chkY = nh - 66.0f;
    QRectF softChkRect(12.0f, chkY, 14.0f, 14.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(state.softPrompt ? UI::Theme::color(217, 119, 6) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(softChkRect, 3.0, 3.0);
    if (state.softPrompt) {
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(softChkRect, Qt::AlignCenter, UI::I18n::text("✓"));
    }
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(UI::Theme::color(203, 213, 225));
    p.drawText(QRectF(30.0f, chkY - 1.0f, 180.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("Soft Prompt (Мягкий промпт)"));

    // Bottom Chain Button: "➔ Analyze Prompt (Chain)"
    float chainY = nh - 40.0f;
    float chainH = 30.0f;
    QRectF chainBtnRect(12.0f, chainY, nw - 24.0f, chainH);
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(139, 92, 246));
    p.drawRoundedRect(chainBtnRect, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(chainBtnRect, Qt::AlignCenter, UI::I18n::text("➔ Analyze Prompt (Chain)"));
}

} // namespace Rendering::Nodes
