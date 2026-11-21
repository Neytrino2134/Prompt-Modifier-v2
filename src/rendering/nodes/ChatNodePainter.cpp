#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "app/VectorIcons.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "canvas/ChatNodeLayout.h"
#include "core/chat/ChatNodeState.h"
#include "services/ModelCatalog.h"
#include <QSvgRenderer>
#include <QPainterPath>

namespace Rendering::Nodes {
namespace {
void drawIcon(QPainter& p, const QRectF& rect, UI::IconType type, const QColor& color, int size = 14) {
    auto svg = UI::VectorIcons::getSvgTemplate(type);
    svg.replace("COLOR", color.name());
    QSvgRenderer renderer(svg.toUtf8());
    renderer.render(&p, QRectF(qRound(rect.center().x() - size / 2.0), qRound(rect.center().y() - size / 2.0), size, size));
}
QString providerName(const QString& model) { return Services::Models::isOpenAiText(model) ? "OpenAI" : "Google"; }
} // namespace

// AI Chat: one conversation node for Google and OpenAI models. Flat controls follow the app theme.
void paintGeminiChat(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const Canvas::ChatLayout layout(node);
    const int hovered = node.getHoveredEditorControl();
    const Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(node);

    const QColor panel = UI::Theme::color(18, 29, 43), idle = UI::Theme::color(24, 36, 52);
    const QColor text = UI::Theme::color(222, 238, 255), muted = UI::Theme::color(139, 167, 195);
    const QColor violet = UI::Theme::violet(), blue = UI::Theme::color(0, 126, 174);
    p.setRenderHint(QPainter::Antialiasing);

    // Flat button: violet when selected, darker under the cursor; idle buttons light up on hover.
    const auto flat = [&](const QRectF& rect, int id, bool selected, bool enabled, const QColor& selectedColor) {
        const bool hover = hovered == id && enabled;
        p.setPen(Qt::NoPen);
        p.setBrush(selected ? (hover ? selectedColor.darker(118) : selectedColor)
                            : hover ? UI::Theme::color(29, 77, 101) : idle);
        p.drawRoundedRect(rect, 6.0, 6.0);
    };

    // 1. Persona tabs
    p.setPen(Qt::NoPen);
    p.setBrush(panel);
    p.drawRoundedRect(layout.personaBar(), 8.0, 8.0);
    const auto& personas = Core::Chat::ChatPersona::getAvailablePersonas();
    for (int i = 0; i < int(personas.size()); ++i) {
        const auto rect = layout.personaItem(i, int(personas.size())).adjusted(2.0, 0.0, -2.0, 0.0);
        const bool active = state.style == personas[i].id;
        const int id = Canvas::ChatLayout::PersonaBase + i;
        const bool hover = hovered == id;
        p.setPen(Qt::NoPen);
        if (active || hover) {
            p.setBrush(active ? (hover ? violet.darker(118) : violet) : UI::Theme::color(29, 77, 101));
            p.drawRoundedRect(rect, 6.0, 6.0);
        }
        p.setFont(makeNodeFont(7.5f, active ? QFont::Bold : QFont::DemiBold));
        p.setPen(active ? QColor(238, 240, 255) : hover ? text : muted);
        QString label = QString::fromStdString(personas[i].label);
        if (label == "Developer") label = "Dev";
        else if (label == "YouTube") label = "YT";
        p.drawText(rect, Qt::AlignCenter, UI::I18n::text(label));
    }

    // 2. Flash / Pro switch (the models behind it are chosen in the app settings)
    p.setPen(Qt::NoPen);
    p.setBrush(panel);
    p.drawRoundedRect(layout.modelBar(), 8.0, 8.0);
    const bool flash = state.model != "pro" && state.model.find("pro") == std::string::npos;
    for (bool pro : {false, true}) {
        const auto rect = layout.modelButton(pro);
        const bool active = pro ? !flash : flash;
        flat(rect, pro ? Canvas::ChatLayout::Pro : Canvas::ChatLayout::Flash, active, true, violet);
        p.setFont(makeNodeFont(7.5f, active ? QFont::Bold : QFont::DemiBold));
        p.setPen(active ? QColor(238, 240, 255) : muted);
        p.drawText(rect, Qt::AlignCenter, UI::I18n::text(pro ? "Pro" : "Flash"));
    }

    // 3. Model row: provider icon, provider and the model that answers the next message
    {
        const QString resolved = QString::fromStdString(state.getResolvedModelName());
        const auto row = layout.infoRow();
        drawIcon(p, QRectF(row.left() + 2, row.top(), 18, row.height()), UI::modelIcon(resolved), muted, 14);
        p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
        p.setPen(muted);
        const QString line = providerName(resolved) + "  ·  " + resolved + (state.useSearch ? "  ·  Web" : "");
        p.drawText(QRectF(row.left() + 24, row.top(), row.width() - 56, row.height()), Qt::AlignVCenter | Qt::AlignLeft,
                   p.fontMetrics().elidedText(line, Qt::ElideRight, int(row.width() - 60)));
        if (!state.messages.empty()) {
            const auto clear = layout.clearButton();
            flat(clear, Canvas::ChatLayout::Clear, false, true, violet);
            drawIcon(p, clear, UI::IconType::TrashCan, hovered == Canvas::ChatLayout::Clear ? text : muted, 13);
        }
    }

    // 4. Composer: input field and flat icon buttons
    const auto composer = layout.composer();
    p.setPen(QPen(node.isTextEditing() ? violet : UI::Theme::color(39, 56, 80), 1.2));
    p.setBrush(UI::Theme::color(24, 32, 47));
    p.drawRoundedRect(composer, 8.0, 8.0);

    const bool hasAtts = !state.attachments.empty();
    const bool canSend = !node.isGenerating() && (!state.currentInput.empty() || hasAtts);
    {   // paste
        const auto r = layout.composerButton(0);
        flat(r, Canvas::ChatLayout::Paste, false, true, violet);
        drawIcon(p, r, UI::IconType::ClipboardPaste, hovered == Canvas::ChatLayout::Paste ? text : muted);
        // attach (image)
        const auto a = layout.composerButton(1);
        flat(a, Canvas::ChatLayout::Attach, hasAtts, true, violet);
        if (hasAtts) {
            p.setPen(QColor(238, 240, 255));
            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.drawText(a, Qt::AlignCenter, QString::number(state.attachments.size()));
        } else {
            drawIcon(p, a, UI::IconType::Image, hovered == Canvas::ChatLayout::Attach ? text : muted);
        }
        // web search toggle
        const auto s = layout.composerButton(2);
        flat(s, Canvas::ChatLayout::Search, state.useSearch, true, violet);
        drawIcon(p, s, UI::IconType::Search, state.useSearch ? QColor(238, 240, 255) : (hovered == Canvas::ChatLayout::Search ? text : muted));
        // send
        const auto d = layout.composerButton(3);
        const bool hoverSend = hovered == Canvas::ChatLayout::Send && canSend;
        p.setPen(Qt::NoPen);
        p.setBrush(node.isGenerating() ? UI::Theme::color(64, 74, 89) : canSend ? (hoverSend ? blue.darker(118) : blue) : UI::Theme::color(44, 54, 68));
        p.drawRoundedRect(d, 6.0, 6.0);
        p.setBrush(canSend || node.isGenerating() ? QColor(255, 255, 255) : UI::Theme::color(126, 140, 160));
        const QPointF c = d.center();
        QPainterPath plane;
        plane.moveTo(c + QPointF(-6, -5.5));
        plane.lineTo(c + QPointF(7, 0));
        plane.lineTo(c + QPointF(-6, 5.5));
        plane.lineTo(c + QPointF(-3, 0));
        plane.closeSubpath();
        p.drawPath(plane);
    }

    // The in-node text field of the composer
    renderNodeTextField(p, node, "chat_input", textController);

    // 5. Message list
    const auto msgListRect = layout.messages();
    const float contentW = layout.contentW;
    p.setPen(Qt::NoPen);
    p.setBrush(panel);
    p.drawRoundedRect(msgListRect, 8.0, 8.0);

    if (state.messages.empty()) {
        const QString resolved = QString::fromStdString(state.getResolvedModelName());
        const QRectF center(msgListRect.left(), msgListRect.top() + msgListRect.height() * 0.30f, contentW, 24.0f);
        drawIcon(p, QRectF(center.center().x() - 12, center.top() - 30, 24, 24), UI::modelIcon(resolved), muted, 22);
        p.setFont(makeNodeFont(9.0f, QFont::DemiBold));
        p.setPen(muted);
        p.drawText(center, Qt::AlignCenter, UI::I18n::text(QString::fromStdString(state.style).toUpper() + " CHAT"));
        p.setFont(makeNodeFont(7.5f));
        p.drawText(QRectF(msgListRect.left(), center.bottom() + 4.0f, contentW, 20.0f), Qt::AlignCenter,
                   UI::I18n::text("Type your query below or connect an upstream text node."));
        return;
    }

    p.save();
    p.setClipRect(msgListRect.adjusted(2, 2, -2, -2));
    const QFont bodyFont = makeNodeFont(8.0f);
    const QFontMetrics fm(bodyFont);
    struct MeasuredMsg {
        bool isUser;
        QString text, promptBlock, groundingText, model;
        QRectF rect;
    };
    std::vector<MeasuredMsg> measured;
    float totalH = 0.0f;
    for (const auto& msg : state.messages) {
        MeasuredMsg mm;
        mm.isUser = msg.role == "user";
        mm.text = QString::fromStdString(msg.content);
        const std::string pb = Core::Chat::ChatNodeState::extractPromptBlock(msg.content);
        if (!pb.empty()) mm.promptBlock = QString::fromStdString(pb);
        if (!msg.groundingSources.empty()) {
            mm.groundingText = "Sources: " + QString::fromStdString(msg.groundingSources[0]);
            if (msg.groundingSources.size() > 1) mm.groundingText += QString(" (+%1 more)").arg(msg.groundingSources.size() - 1);
        }
        if (!mm.isUser) mm.model = QString::fromStdString(msg.model);
        const float maxBubbleW = contentW * (mm.isUser ? 0.80f : 0.88f);
        const QRect bound = fm.boundingRect(QRect(0, 0, int(maxBubbleW - 16.0f), 10000), Qt::TextWordWrap, mm.text);
        float bH = std::max(22.0f, float(bound.height()) + 14.0f);
        if (!mm.promptBlock.isEmpty()) bH += 48.0f;
        if (!mm.groundingText.isEmpty()) bH += 18.0f;
        if (!mm.model.isEmpty()) bH += 14.0f;
        const float bW = std::clamp(float(bound.width()) + 18.0f, 60.0f, maxBubbleW);
        const float bX = mm.isUser ? float(msgListRect.right()) - 8.0f - bW : float(msgListRect.left()) + 8.0f;
        mm.rect = QRectF(bX, 0.0f, bW, bH);
        totalH += bH + 6.0f;
        measured.push_back(mm);
    }
    if (node.isGenerating()) totalH += 28.0f;

    const float maxScroll = std::max(0.0f, totalH - float(msgListRect.height()) + 12.0f);
    const float scrollY = std::clamp(state.scrollOffsetY, 0.0f, maxScroll);
    float curY = float(msgListRect.top()) + 6.0f - scrollY;

    for (auto& mm : measured) {
        mm.rect.moveTop(curY);
        if (mm.rect.bottom() >= msgListRect.top() && mm.rect.top() <= msgListRect.bottom()) {
            p.setPen(mm.isUser ? Qt::NoPen : QPen(UI::Theme::color(39, 56, 80), 1.0));
            p.setBrush(mm.isUser ? blue : idle);
            p.drawRoundedRect(mm.rect, 8.0, 8.0);

            p.setFont(bodyFont);
            p.setPen(mm.isUser ? QColor(255, 255, 255) : text);
            QRectF textRect = mm.rect.adjusted(8.0, 6.0, -8.0, -6.0);
            if (!mm.promptBlock.isEmpty()) textRect.setHeight(textRect.height() - 48.0f);
            if (!mm.groundingText.isEmpty()) textRect.setHeight(textRect.height() - 18.0f);
            if (!mm.model.isEmpty()) textRect.setHeight(textRect.height() - 14.0f);
            p.drawText(textRect, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, mm.text);

            float tail = float(mm.rect.bottom()) - 4.0f; // lines stacked from the bottom of the bubble
            if (!mm.model.isEmpty()) {
                p.setFont(makeNodeFont(6.5f, QFont::DemiBold));
                p.setPen(muted);
                p.drawText(QRectF(mm.rect.left() + 8.0f, tail - 12.0f, mm.rect.width() - 16.0f, 12.0f), Qt::AlignLeft | Qt::AlignVCenter,
                           providerName(mm.model) + " · " + mm.model);
                tail -= 14.0f;
            }
            if (!mm.groundingText.isEmpty()) {
                p.setFont(makeNodeFont(6.5f));
                p.setPen(UI::Theme::primary());
                p.drawText(QRectF(mm.rect.left() + 8.0f, tail - 14.0f, mm.rect.width() - 16.0f, 14.0f), Qt::AlignLeft | Qt::AlignVCenter,
                           p.fontMetrics().elidedText(mm.groundingText, Qt::ElideRight, int(mm.rect.width() - 16.0f)));
                tail -= 18.0f;
            }
            if (!mm.promptBlock.isEmpty()) {
                const QRectF pbRect(mm.rect.left() + 6.0f, tail - 40.0f, mm.rect.width() - 12.0f, 40.0f);
                p.setPen(QPen(UI::Theme::primary(), 1.0));
                p.setBrush(panel);
                p.drawRoundedRect(pbRect, 5.0, 5.0);
                p.setFont(makeNodeFont(6.5f, QFont::Bold));
                p.setPen(UI::Theme::primary());
                p.drawText(QRectF(pbRect.left() + 6.0f, pbRect.top() + 2.0f, pbRect.width() - 12.0f, 12.0f), Qt::AlignLeft, UI::I18n::text("PROMPT OUTPUT"));
                p.setFont(makeNodeFont(7.0f));
                p.setPen(text);
                p.drawText(QRectF(pbRect.left() + 6.0f, pbRect.top() + 14.0f, pbRect.width() - 12.0f, 24.0f), Qt::TextWordWrap | Qt::AlignLeft, mm.promptBlock);
            }
        }
        curY += float(mm.rect.height()) + 6.0f;
    }

    if (node.isGenerating()) {
        const QRectF indicator(msgListRect.left() + 8.0f, curY, 60.0f, 22.0f);
        p.setPen(Qt::NoPen);
        p.setBrush(idle);
        p.drawRoundedRect(indicator, 8.0, 8.0);
        p.setFont(makeNodeFont(8.0f, QFont::Bold));
        p.setPen(UI::Theme::primary());
        p.drawText(indicator, Qt::AlignCenter, "• • •");
    }
    p.restore();
}

} // namespace Rendering::Nodes
