#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "services/PreviewImageCache.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "core/sequence/SequenceNodeStates.h"
#include <QFile>

namespace Rendering::Nodes {

void paintPromptSequenceEditor(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto *textController = context.textController;
    const float nw = context.width;
    const float nh = context.height;
    const float contentY = context.contentY;

    auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(node);
    float padX = 12.0f;
    float totalW = nw;
    float totalH = nh;
    float boxW = totalW - 24.0f;

    // 1. Top bar: Model toggle + Add Scene pill
    float topBarY = contentY + 4.0f;
    float topBarH = 26.0f;

    // Model pill
    QRectF modelPill(padX, topBarY, 80.0f, topBarH);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.drawRoundedRect(modelPill, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(168, 85, 247));
    p.drawText(modelPill, Qt::AlignCenter, UI::I18n::text(state.model == "pro" ? "⭐ Pro" : "⚡ Flash"));

    // Add Scene pill
    QRectF addScenePill(totalW - padX - 86.0f, topBarY, 86.0f, topBarH);
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.setPen(QPen(UI::Theme::color(168, 85, 247, 180), 1.0));
    p.drawRoundedRect(addScenePill, 4.0, 4.0);
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(addScenePill, Qt::AlignCenter, UI::I18n::text("+ Add Scene"));
    p.restore();

    // 2. Instructions text field
    renderNodeTextField(p, node, "instructions", textController);

    // 3. Middle scenes list / cards
    float scenesY = contentY + 34.0f + 46.0f + 8.0f;
    float promptFieldY = totalH - 42.0f - 54.0f - 6.0f;
    float scenesH = std::max(60.0f, promptFieldY - scenesY - 8.0f);

    QRectF scenesRect(padX, scenesY, boxW, scenesH);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.setPen(QPen(UI::Theme::color(30, 41, 59), 1.0));
    p.drawRoundedRect(scenesRect, 6.0, 6.0);

    // Draw up to 3 scene rows
    float rowH = 26.0f;
    int numScenes = static_cast<int>(state.sourcePrompts.size());
    for (int i = 0; i < std::min(numScenes, 3); ++i) {
        const auto &item = state.sourcePrompts[i];
        QRectF rowRect(padX + 4.0f, scenesY + 4.0f + i * (rowH + 3.0f), boxW - 8.0f, rowH);
        bool isSel = (i == state.selectedFrameIndex);

        p.setBrush(isSel ? UI::Theme::color(49, 46, 129, 180) : UI::Theme::color(24, 32, 47));
        p.setPen(QPen(isSel ? UI::Theme::color(168, 85, 247) : UI::Theme::color(51, 65, 85), isSel ? 1.5 : 1.0));
        p.drawRoundedRect(rowRect, 4.0, 4.0);

        // Badge [S1]
        QRectF badgeRect(rowRect.left() + 4.0f, rowRect.top() + 3.0f, 36.0f, rowH - 6.0f);
        p.setBrush(UI::Theme::color(168, 85, 247, 80));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(badgeRect, 3.0, 3.0);
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(UI::Theme::color(216, 180, 254));
        p.drawText(badgeRect, Qt::AlignCenter, UI::I18n::text(QString("S%1").arg(item.sceneNumber)));

        // Prompt preview text
        QRectF textR(badgeRect.right() + 6.0f, rowRect.top(), rowRect.width() - 48.0f, rowH);
        p.setFont(makeNodeFont(7.8f, QFont::Normal));
        p.setPen(isSel ? UI::Theme::color(248, 250, 252) : UI::Theme::color(148, 163, 184));
        QString promptSnippet = QString::fromStdString(item.prompt).replace("\n", " ");
        QFontMetrics fm(p.font());
        p.drawText(textR, Qt::AlignVCenter | Qt::AlignLeft,
                   fm.elidedText(promptSnippet, Qt::ElideRight, int(textR.width())));
    }
    p.restore();

    // 4. Selected scene prompt text field
    renderNodeTextField(p, node, "content", textController);

    // 5. Bottom action buttons
    float btnY = totalH - 40.0f;
    float btnH = 32.0f;
    QRectF modifyBtn(padX, btnY, boxW - 84.0f, btnH);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient modGrad(modifyBtn.topLeft(), modifyBtn.bottomRight());
    modGrad.setColorAt(0.0, UI::Theme::color(147, 51, 234));
    modGrad.setColorAt(1.0, UI::Theme::color(126, 34, 206));
    p.setBrush(modGrad);
    p.setPen(QPen(UI::Theme::color(192, 132, 252), 1.0));
    p.drawRoundedRect(modifyBtn, 5.0, 5.0);
    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(modifyBtn, Qt::AlignCenter, UI::I18n::text(state.isModifying ? "⏳ Modifying..." : "✨ Modify Sequence"));

    QRectF copyBtn(totalW - padX - 78.0f, btnY, 78.0f, btnH);
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.drawRoundedRect(copyBtn, 5.0, 5.0);
    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(copyBtn, Qt::AlignCenter, UI::I18n::text("📋 Copy"));
    p.restore();
}

void paintImageSequenceGenerator(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto *textController = context.textController;
    const float nw = context.width;
    const float nh = context.height;
    const float contentY = context.contentY;

    auto state = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(node);
    float padX = 12.0f;
    float totalW = nw;
    float totalH = nh;
    float boxW = totalW - 24.0f;

    // 1. Top Frame Preview Slot
    float imgAreaH = 150.0f;
    QRectF imgBox(padX, contentY + 4.0f, boxW, imgAreaH);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.setPen(QPen(UI::Theme::color(30, 41, 59), 1.0));
    p.drawRoundedRect(imgBox, 6.0, 6.0);

    int curIdx = state.selectedFrameIndex;
    std::string currentPath;
    if (curIdx >= 0 && curIdx < static_cast<int>(state.frames.size())) {
        currentPath = state.frames[curIdx].imagePath;
    }

    if (!currentPath.empty() && QFile::exists(QString::fromStdString(currentPath))) {
        QImage previewImg =
            Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(currentPath));
        if (!previewImg.isNull()) {
            QImage scaled =
                previewImg.scaled(imgBox.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QRectF drawRect(imgBox.center().x() - scaled.width() * 0.5f,
                            imgBox.center().y() - scaled.height() * 0.5f, scaled.width(), scaled.height());
            p.drawImage(drawRect, scaled);
        }
    } else {
        p.setFont(makeNodeFont(9.0f, QFont::Normal));
        p.setPen(UI::Theme::color(100, 116, 139));
        QString msg = state.frames.empty() ? "No frames configured"
                                           : QString("Frame %1: No image rendered yet").arg(curIdx + 1);
        p.drawText(imgBox, Qt::AlignCenter, UI::I18n::text(msg));
    }

    // Frame badge at top-left of image box
    if (!state.frames.empty()) {
        QRectF badgeRect(imgBox.left() + 6.0f, imgBox.top() + 6.0f, 90.0f, 20.0f);
        p.setBrush(UI::Theme::color(0, 0, 0, 160));
        p.setPen(QPen(UI::Theme::color(225, 29, 72, 200), 1.0));
        p.drawRoundedRect(badgeRect, 3.0, 3.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(UI::Theme::color(254, 205, 211));
        p.drawText(badgeRect, Qt::AlignCenter, UI::I18n::text(QString("🎬 Frame %1 / %2").arg(curIdx + 1).arg(state.frames.size())));
    }
    p.restore();

    // 2. Frame Scrubber / Carousel
    float scrubY = imgBox.bottom() + 6.0f;
    float scrubH = 34.0f;
    QRectF scrubRect(padX, scrubY, boxW, scrubH);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(UI::Theme::color(24, 32, 47));
    p.setPen(QPen(UI::Theme::color(39, 49, 66), 1.0));
    p.drawRoundedRect(scrubRect, 5.0, 5.0);

    float chipW = 28.0f;
    float chipH = 24.0f;
    int maxChips = std::min(static_cast<int>(state.frames.size()), 8);
    for (int i = 0; i < maxChips; ++i) {
        QRectF chip(scrubRect.left() + 6.0f + i * (chipW + 5.0f), scrubRect.top() + 5.0f, chipW, chipH);
        bool isSel = (i == curIdx);
        bool hasImg = !state.frames[i].imagePath.empty();

        p.setBrush(isSel ? UI::Theme::color(225, 29, 72) : (hasImg ? UI::Theme::color(51, 65, 85) : UI::Theme::color(30, 41, 59)));
        p.setPen(QPen(isSel ? UI::Theme::color(254, 205, 211) : UI::Theme::color(71, 85, 105), isSel ? 1.5 : 1.0));
        p.drawRoundedRect(chip, 3.0, 3.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(isSel ? Qt::white : UI::Theme::color(203, 213, 225));
        p.drawText(chip, Qt::AlignCenter, UI::I18n::text(QString::number(i + 1)));
    }
    p.restore();

    // 3. Prompt text field for selected frame
    renderNodeTextField(p, node, "content", textController);

    // 4. Bottom action controls
    float bottomY = totalH - 40.0f;
    float btnH = 32.0f;
    QRectF genBtn(padX, bottomY, boxW - 84.0f, btnH);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient genGrad(genBtn.topLeft(), genBtn.bottomRight());
    genGrad.setColorAt(0.0, UI::Theme::color(225, 29, 72));
    genGrad.setColorAt(1.0, UI::Theme::color(190, 18, 60));
    p.setBrush(genGrad);
    p.setPen(QPen(UI::Theme::color(251, 113, 133), 1.0));
    p.drawRoundedRect(genBtn, 5.0, 5.0);
    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(genBtn, Qt::AlignCenter, UI::I18n::text(state.isGenerating ? "⏳ Generating..." : "▶️ Generate Sequence"));

    QRectF clearBtn(totalW - padX - 78.0f, bottomY, 78.0f, btnH);
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.drawRoundedRect(clearBtn, 5.0, 5.0);
    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(clearBtn, Qt::AlignCenter, UI::I18n::text("🗑️ Clear"));
    p.restore();
}

} // namespace Rendering::Nodes
