#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "core/chat/ChatNodeState.h"

namespace Rendering::Nodes {

void paintGeminiChat(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const float nh = context.height;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;

    Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(node);

    // 1. Sub-header bar: Persona Tabs + Model Switch
    float subHeaderY = contentY;
    float subHeaderH = 30.0f;
    float modelW = 64.0f;
    float tabsW = contentW - modelW - 8.0f;
    QRectF tabsRect(10.0f, subHeaderY, tabsW, subHeaderH);

    p.setPen(QPen(UI::Theme::color(51, 65, 85, 160), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42, 220));
    p.drawRoundedRect(tabsRect, 5.0, 5.0);

    const auto& personas = Core::Chat::ChatPersona::getAvailablePersonas();
    float tabItemW = tabsW / std::max(1.0f, static_cast<float>(personas.size()));
    for (size_t i = 0; i < personas.size(); ++i) {
        const auto& pers = personas[i];
        QRectF itemRect(tabsRect.left() + i * tabItemW, subHeaderY + 2.0f, tabItemW, subHeaderH - 4.0f);
        bool isActive = (state.style == pers.id);
        if (isActive) {
            p.setPen(Qt::NoPen);
            p.setBrush(UI::Theme::color(51, 65, 85));
            p.drawRoundedRect(itemRect.adjusted(2.0, 1.0, -2.0, -1.0), 3.0, 3.0);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(UI::Theme::color(16, 185, 129));
        } else {
            p.setFont(makeNodeFont(7.0f, QFont::Normal));
            p.setPen(UI::Theme::color(148, 163, 184));
        }
        QString labelStr = QString::fromStdString(pers.label);
        if (labelStr == "Developer") labelStr = "Dev";
        else if (labelStr == "YouTube") labelStr = "YT";
        p.drawText(itemRect, Qt::AlignCenter, UI::I18n::text(labelStr));
    }

    // Draw model toggle switch
    QRectF modelRect(tabsRect.right() + 8.0f, subHeaderY, modelW, subHeaderH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85, 160), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42, 220));
    p.drawRoundedRect(modelRect, 5.0, 5.0);

    bool isFlash = (state.model == "flash" || state.model.find("flash") != std::string::npos);
    QRectF flashPill(modelRect.left() + 2.0f, modelRect.top() + 2.0f, (modelW - 4.0f) * 0.5f, subHeaderH - 4.0f);
    QRectF proPill(flashPill.right(), modelRect.top() + 2.0f, (modelW - 4.0f) * 0.5f, subHeaderH - 4.0f);

    p.setPen(Qt::NoPen);
    if (isFlash) {
        p.setBrush(UI::Theme::color(16, 185, 129));
        p.drawRoundedRect(flashPill, 3.0, 3.0);
    } else {
        p.setBrush(UI::Theme::color(139, 92, 246));
        p.drawRoundedRect(proPill, 3.0, 3.0);
    }

    p.setFont(makeNodeFont(7.0f, isFlash ? QFont::Bold : QFont::Normal));
    p.setPen(isFlash ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(flashPill, Qt::AlignCenter, UI::I18n::text("⚡Flash"));

    p.setFont(makeNodeFont(7.0f, !isFlash ? QFont::Bold : QFont::Normal));
    p.setPen(!isFlash ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(proPill, Qt::AlignCenter, UI::I18n::text("⭐Pro"));

    // 2. Composer Geometry
    float composerH = 92.0f;
    float composerY = nh - composerH - 12.0f;
    QRectF composerRect(10.0f, composerY, contentW, composerH);

    p.setPen(QPen(node.isTextEditing() ? UI::Theme::color(16, 185, 129) : UI::Theme::color(47, 59, 82), 1.2));
    p.setBrush(UI::Theme::color(24, 32, 47));
    p.drawRoundedRect(composerRect, 6.0, 6.0);

    // Action buttons on right of composer
    float btnW = 28.0f;
    float btnColX = composerRect.right() - btnW - 6.0f;
    float btnYStart = composerRect.top() + 4.0f;
    float btnH = 18.0f;
    float btnGap = 3.0f;

    QRectF pasteBtn(btnColX, btnYStart, btnW, btnH);
    QRectF attachBtn(btnColX, btnYStart + (btnH + btnGap), btnW, btnH);
    QRectF searchBtn(btnColX, btnYStart + (btnH + btnGap) * 2.0f, btnW, btnH);
    QRectF sendBtn(btnColX, btnYStart + (btnH + btnGap) * 3.0f, btnW, btnH);

    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(pasteBtn, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f));
    p.setPen(UI::Theme::color(203, 213, 225));
    p.drawText(pasteBtn, Qt::AlignCenter, UI::I18n::text("📋"));

    bool hasAtts = !state.attachments.empty();
    p.setBrush(hasAtts ? UI::Theme::color(16, 185, 129, 140) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(attachBtn, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f));
    p.setPen(hasAtts ? Qt::white : UI::Theme::color(203, 213, 225));
    p.drawText(attachBtn, Qt::AlignCenter, UI::I18n::text(hasAtts ? QString::number(state.attachments.size()) : "📎"));

    p.setBrush(state.useSearch ? UI::Theme::color(37, 99, 235) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(searchBtn, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f));
    p.setPen(state.useSearch ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(searchBtn, Qt::AlignCenter, UI::I18n::text("🌐"));

    bool canSend = !node.isGenerating() && (!state.currentInput.empty() || !state.attachments.empty());
    p.setBrush(node.isGenerating() ? UI::Theme::color(51, 65, 85) : (canSend ? UI::Theme::color(16, 185, 129) : UI::Theme::color(30, 41, 59)));
    p.drawRoundedRect(sendBtn, 3.0, 3.0);
    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(canSend ? Qt::white : UI::Theme::color(100, 116, 139));
    p.drawText(sendBtn, Qt::AlignCenter, UI::I18n::text("➤"));

    // 3. Render in-node text field for chat input
    renderNodeTextField(p, node, "chat_input", textController);

    // 4. Message List Area
    float msgListY = subHeaderY + subHeaderH + 6.0f;
    float msgListH = composerY - msgListY - 6.0f;
    QRectF msgListRect(10.0f, msgListY, contentW, msgListH);

    p.setPen(QPen(UI::Theme::color(30, 41, 59), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42, 160));
    p.drawRoundedRect(msgListRect, 5.0, 5.0);

    if (state.messages.empty()) {
        p.setFont(makeNodeFont(9.0f, QFont::DemiBold));
        p.setPen(UI::Theme::color(100, 116, 139));
        QRectF emptyIconRect(msgListRect.left(), msgListRect.top() + msgListH * 0.30f, contentW, 24.0f);
        p.drawText(emptyIconRect, Qt::AlignCenter, UI::I18n::text("💬 " + QString::fromStdString(state.style).toUpper() + " CHAT"));
        p.setFont(makeNodeFont(7.5f));
        QRectF emptyTipRect(msgListRect.left(), emptyIconRect.bottom() + 4.0f, contentW, 20.0f);
        p.drawText(emptyTipRect, Qt::AlignCenter, UI::I18n::text("Type your query below or connect an upstream text node."));
    } else {
        p.save();
        p.setClipRect(msgListRect.adjusted(2, 2, -2, -2));

        QFont userFont = makeNodeFont(8.0f);
        QFont assistantFont = makeNodeFont(8.0f);
        QFontMetrics ufm(userFont);
        QFontMetrics afm(assistantFont);

        float totalH = 0.0f;
        struct MeasuredMsg {
            bool isUser;
            QString text;
            QString promptBlock;
            QString groundingText;
            QRectF rect;
        };
        std::vector<MeasuredMsg> measured;

        for (const auto& msg : state.messages) {
            MeasuredMsg mm;
            mm.isUser = (msg.role == "user");
            mm.text = QString::fromStdString(msg.content);
            std::string pb = Core::Chat::ChatNodeState::extractPromptBlock(msg.content);
            if (!pb.empty()) mm.promptBlock = QString::fromStdString(pb);
            if (!msg.groundingSources.empty()) {
                mm.groundingText = "Sources: " + QString::fromStdString(msg.groundingSources[0]);
                if (msg.groundingSources.size() > 1) mm.groundingText += QString(" (+%1 more)").arg(msg.groundingSources.size() - 1);
            }

            float maxBubbleW = contentW * (mm.isUser ? 0.80f : 0.88f);
            const auto& fm = mm.isUser ? ufm : afm;
            QRect bound = fm.boundingRect(QRect(0, 0, static_cast<int>(maxBubbleW - 16.0f), 10000), Qt::TextWordWrap, mm.text);
            float bH = std::max(22.0f, static_cast<float>(bound.height()) + 14.0f);
            if (!mm.promptBlock.isEmpty()) bH += 48.0f;
            if (!mm.groundingText.isEmpty()) bH += 18.0f;

            float bW = std::clamp(static_cast<float>(bound.width()) + 18.0f, 60.0f, maxBubbleW);
            float bX = mm.isUser ? (msgListRect.right() - 8.0f - bW) : (msgListRect.left() + 8.0f);
            mm.rect = QRectF(bX, 0.0f, bW, bH);
            totalH += bH + 6.0f;
            measured.push_back(mm);
        }

        if (node.isGenerating()) {
            totalH += 28.0f;
        }

        float maxScroll = std::max(0.0f, totalH - msgListH + 12.0f);
        float scrollY = std::clamp(state.scrollOffsetY, 0.0f, maxScroll);
        float curY = msgListRect.top() + 6.0f - scrollY;

        for (auto& mm : measured) {
            mm.rect.moveTop(curY);
            if (mm.rect.bottom() >= msgListRect.top() && mm.rect.top() <= msgListRect.bottom()) {
                p.setPen(mm.isUser ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
                p.setBrush(mm.isUser ? UI::Theme::color(16, 185, 129) : UI::Theme::color(30, 41, 59));
                p.drawRoundedRect(mm.rect, 6.0, 6.0);

                p.setFont(mm.isUser ? userFont : assistantFont);
                p.setPen(mm.isUser ? Qt::white : UI::Theme::color(241, 245, 249));
                QRectF textRect = mm.rect.adjusted(8.0, 6.0, -8.0, -6.0);
                if (!mm.promptBlock.isEmpty()) textRect.setHeight(textRect.height() - 48.0f);
                if (!mm.groundingText.isEmpty()) textRect.setHeight(textRect.height() - 18.0f);
                p.drawText(textRect, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, mm.text);

                if (!mm.promptBlock.isEmpty()) {
                    QRectF pbRect(mm.rect.left() + 6.0f, mm.rect.bottom() - (mm.groundingText.isEmpty() ? 44.0f : 62.0f), mm.rect.width() - 12.0f, 40.0f);
                    p.setPen(QPen(UI::Theme::color(16, 185, 129, 200), 1.0));
                    p.setBrush(UI::Theme::color(15, 23, 42));
                    p.drawRoundedRect(pbRect, 4.0, 4.0);

                    p.setFont(makeNodeFont(6.5f, QFont::Bold));
                    p.setPen(UI::Theme::color(16, 185, 129));
                    p.drawText(QRectF(pbRect.left() + 6.0f, pbRect.top() + 2.0f, pbRect.width() - 12.0f, 12.0f), Qt::AlignLeft, UI::I18n::text("PROMPT OUTPUT"));

                    p.setFont(makeNodeFont(7.0f));
                    p.setPen(UI::Theme::color(226, 232, 240));
                    p.drawText(QRectF(pbRect.left() + 6.0f, pbRect.top() + 14.0f, pbRect.width() - 12.0f, 24.0f), Qt::TextWordWrap | Qt::AlignLeft, mm.promptBlock);
                }

                if (!mm.groundingText.isEmpty()) {
                    QRectF gRect(mm.rect.left() + 6.0f, mm.rect.bottom() - 16.0f, mm.rect.width() - 12.0f, 14.0f);
                    p.setFont(makeNodeFont(6.5f));
                    p.setPen(UI::Theme::color(56, 189, 248));
                    p.drawText(gRect, Qt::AlignLeft | Qt::AlignVCenter, mm.groundingText);
                }
            }
            curY += mm.rect.height() + 6.0f;
        }

        if (node.isGenerating()) {
            QRectF indRect(msgListRect.left() + 8.0f, curY, 60.0f, 22.0f);
            p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
            p.setBrush(UI::Theme::color(30, 41, 59));
            p.drawRoundedRect(indRect, 6.0, 6.0);

            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.setPen(UI::Theme::color(16, 185, 129));
            p.drawText(indRect, Qt::AlignCenter, UI::I18n::text("• • •"));
        }

        p.restore();
    }
}

} // namespace Rendering::Nodes
