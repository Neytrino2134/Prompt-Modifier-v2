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
#include <mutex>
#include <unordered_map>
#include <cmath>

namespace Rendering::Nodes {
namespace {
void drawIcon(QPainter& p, const QRectF& rect, UI::IconType type, const QColor& color, int size = 14) {
    auto svg = UI::VectorIcons::getSvgTemplate(type);
    svg.replace("COLOR", color.name());
    QSvgRenderer renderer(svg.toUtf8());
    renderer.render(&p, QRectF(qRound(rect.center().x() - size / 2.0), qRound(rect.center().y() - size / 2.0), size, size));
}
QString providerName(const QString& model) { return Services::Models::isOpenAiText(model) ? "OpenAI" : "Google"; }

// Flat line icons of the chat modes, drawn on a unit square scaled to `box`: stroke only, so they follow the
// theme colour passed in.
void drawModeIcon(QPainter& p, const QRectF& box, const std::string& mode, const QColor& color) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const double s = std::min(box.width(), box.height());
    const QPointF o(box.center().x() - s / 2, box.center().y() - s / 2);
    const auto pt = [&](double x, double y) { return QPointF(o.x() + x * s, o.y() + y * s); };
    p.setPen(QPen(color, std::max(1.4, s / 15.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const auto star = [&](QPointF c, double r) { // four-point sparkle
        QPainterPath path;
        path.moveTo(c.x(), c.y() - r);
        path.quadTo(c, QPointF(c.x() + r, c.y()));
        path.quadTo(c, QPointF(c.x(), c.y() + r));
        path.quadTo(c, QPointF(c.x() - r, c.y()));
        path.quadTo(c, QPointF(c.x(), c.y() - r));
        p.drawPath(path);
    };
    if (mode == "friend") { // heart
        QPainterPath path;
        path.moveTo(pt(0.5, 0.84));
        path.cubicTo(pt(0.04, 0.54), pt(0.12, 0.10), pt(0.5, 0.32));
        path.cubicTo(pt(0.88, 0.10), pt(0.96, 0.54), pt(0.5, 0.84));
        p.drawPath(path);
    } else if (mode == "prompt") { // terminal prompt  >_
        p.drawRoundedRect(QRectF(pt(0.12, 0.2), pt(0.88, 0.8)), 0.1 * s, 0.1 * s);
        p.drawPolyline(QPolygonF({pt(0.27, 0.4), pt(0.4, 0.5), pt(0.27, 0.6)}));
        p.drawLine(pt(0.48, 0.62), pt(0.68, 0.62));
    } else if (mode == "script") { // clapperboard
        p.drawRoundedRect(QRectF(pt(0.14, 0.4), pt(0.86, 0.84)), 0.07 * s, 0.07 * s);
        p.drawRoundedRect(QRectF(pt(0.14, 0.18), pt(0.86, 0.34)), 0.05 * s, 0.05 * s);
        for (double x : {0.3, 0.5, 0.7}) p.drawLine(pt(x, 0.18), pt(x + 0.1, 0.34));
    } else if (mode == "youtube") { // video tile with a play triangle
        p.drawRoundedRect(QRectF(pt(0.08, 0.24), pt(0.92, 0.76)), 0.15 * s, 0.15 * s);
        p.setBrush(color);
        p.drawPolygon(QPolygonF({pt(0.42, 0.38), pt(0.42, 0.62), pt(0.63, 0.5)}));
    } else if (mode == "developer") { // </>
        p.drawPolyline(QPolygonF({pt(0.36, 0.3), pt(0.16, 0.5), pt(0.36, 0.7)}));
        p.drawPolyline(QPolygonF({pt(0.64, 0.3), pt(0.84, 0.5), pt(0.64, 0.7)}));
        p.drawLine(pt(0.56, 0.24), pt(0.44, 0.76));
    } else if (mode == "flash") { // lightning bolt
        p.setBrush(color);
        p.drawPolygon(QPolygonF({pt(0.58, 0.06), pt(0.2, 0.56), pt(0.46, 0.56), pt(0.4, 0.94), pt(0.8, 0.4), pt(0.54, 0.4)}));
    } else if (mode == "pro") { // five-point star
        QPolygonF star5;
        for (int i = 0; i < 10; ++i) {
            const double pi = 3.14159265358979, a = -pi / 2 + i * pi / 5, r = i % 2 ? 0.2 : 0.46;
            star5 << pt(0.5 + r * std::cos(a), 0.54 + r * std::sin(a));
        }
        p.setBrush(color);
        p.drawPolygon(star5);
    } else { // general: sparkles
        star(pt(0.44, 0.56), 0.34 * s);
        star(pt(0.78, 0.22), 0.14 * s);
    }
    p.restore();
}

struct MeasuredMsg {
    bool isUser;
    QString text, promptBlock, groundingText, model;
    float w, h;
    QRectF rect;
};
// Sizes of the message bubbles. Measuring wraps every text, so it is redone only when the conversation or the
// node width changes, not on every repaint (hover, animation frames).
std::vector<MeasuredMsg> measureMessages(uint64_t nodeId, size_t hash, const Core::Chat::ChatNodeState& state, float contentW) {
    struct Entry { size_t hash{0}; float width{0}; std::vector<MeasuredMsg> messages; };
    static std::mutex mutex;
    static std::unordered_map<uint64_t, Entry> cache;
    std::lock_guard<std::mutex> lock(mutex);
    auto& entry = cache[nodeId];
    if (hash != 0 && entry.hash == hash && entry.width == contentW && entry.messages.size() == state.messages.size())
        return entry.messages;
    const QFontMetrics fm(makeNodeFont(8.0f));
    std::vector<MeasuredMsg> result;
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
        mm.h = std::max(22.0f, float(bound.height()) + 14.0f);
        if (!mm.promptBlock.isEmpty()) mm.h += 48.0f;
        if (!mm.groundingText.isEmpty()) mm.h += 18.0f;
        if (!mm.model.isEmpty()) mm.h += 14.0f;
        mm.w = std::clamp(float(bound.width()) + 18.0f, 60.0f, maxBubbleW);
        result.push_back(mm);
    }
    entry = {hash, contentW, result};
    return result;
}} // namespace

// Flash / Pro switch: flat two-part pill with a violet highlight that slides to the chosen model (node header and
// body fallback). The font is the same for both parts, so nothing changes size when the model changes.
void paintChatModelSwitch(QPainter& p, const Canvas::NodeEntity& node) {
    const Canvas::ChatLayout layout(node);
    const int hovered = node.getHoveredEditorControl();
    const auto cached = Core::Chat::cachedState(node);
    const auto& state = cached.state;
    const bool flash = state.model != "pro" && state.model.find("pro") == std::string::npos;
    const float position = Canvas::ChatLayout::slide(node, "chat_model_from", "chat_model_par", Canvas::ChatLayout::kModelAnim, flash ? 0.f : 1.f);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(15, 23, 42, 190));
    p.drawRoundedRect(layout.modelSwitch(), 8.0, 8.0);
    // sliding highlight
    const auto left = layout.modelButton(false), right = layout.modelButton(true);
    const QRectF highlight(left.x() + (right.x() - left.x()) * position, left.y(), left.width(), left.height());
    const bool overActive = hovered == (flash ? Canvas::ChatLayout::Flash : Canvas::ChatLayout::Pro);
    p.setBrush(overActive ? UI::Theme::violet().darker(118) : UI::Theme::violet());
    p.drawRoundedRect(highlight, 6.0, 6.0);
    for (bool pro : {false, true}) {
        const auto rect = layout.modelButton(pro);
        const bool hover = hovered == (pro ? Canvas::ChatLayout::Pro : Canvas::ChatLayout::Flash);
        const bool active = std::abs(position - (pro ? 1.f : 0.f)) < 0.5f;
        if (!active && hover) { // idle part under the cursor
            p.setPen(Qt::NoPen);
            p.setBrush(UI::Theme::color(29, 77, 101));
            p.drawRoundedRect(rect, 6.0, 6.0);
        }
        const QColor ink = active ? QColor(238, 240, 255) : hover ? UI::Theme::color(222, 238, 255) : UI::Theme::color(139, 167, 195);
        drawModeIcon(p, QRectF(rect.left() + 8, rect.center().y() - 7, 14, 14), pro ? "pro" : "flash", ink);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold)); // one weight for both states
        p.setPen(ink);
        p.drawText(rect.adjusted(25, 0, -2, 0), Qt::AlignCenter, UI::I18n::text(pro ? "Pro" : "Flash"));
    }
    p.restore();
}// AI Chat: one conversation node for Google and OpenAI models. Flat controls follow the app theme.
void paintGeminiChat(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const Canvas::ChatLayout layout(node);
    const int hovered = node.getHoveredEditorControl();
    const auto cachedState = Core::Chat::cachedState(node);
    const Core::Chat::ChatNodeState& state = cachedState.state;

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

    // 1. One panel for the chat modes. Closed: text tabs. Open (tab below it): every mode also shows its icon.
    const auto& personas = Core::Chat::ChatPersona::getAvailablePersonas();
    {
        const float open = layout.modesProgress;
        const auto panelRect = layout.personaPanel();
        p.setPen(Qt::NoPen);
        p.setBrush(panel);
        p.drawRoundedRect(panelRect, 8.0, 8.0);
        p.save();
        p.setClipRect(panelRect);
        const int count = int(personas.size());
        int activeIndex = 0;
        for (int i = 0; i < count; ++i)
            if (state.style == personas[i].id) activeIndex = i;
        // the violet highlight slides from the previous mode to the chosen one
        const float position = Canvas::ChatLayout::slide(node, "chat_persona_from", "chat_persona_par", Canvas::ChatLayout::kPersonaAnim, float(activeIndex));
        {
            const auto first = layout.personaItem(0, count).adjusted(2.0, 0.0, -2.0, 0.0);
            const auto last = layout.personaItem(std::max(0, count - 1), count).adjusted(2.0, 0.0, -2.0, 0.0);
            const double step = count > 1 ? (last.x() - first.x()) / (count - 1) : 0.0;
            const QRectF highlight(first.x() + step * position, first.y(), first.width(), first.height());
            const bool overActive = hovered == Canvas::ChatLayout::PersonaBase + activeIndex;
            p.setPen(Qt::NoPen);
            p.setBrush(overActive ? violet.darker(118) : violet);
            p.drawRoundedRect(highlight, 8.0, 8.0);
        }
        for (int i = 0; i < count; ++i) {
            const auto item = layout.personaItem(i, count).adjusted(2.0, 0.0, -2.0, 0.0);
            const bool active = std::abs(position - float(i)) < 0.5f;
            const bool hover = hovered == Canvas::ChatLayout::PersonaBase + i;
            if (!active && hover) {
                p.setPen(Qt::NoPen);
                p.setBrush(UI::Theme::color(29, 77, 101));
                p.drawRoundedRect(item, 8.0, 8.0);
            }
            const QColor ink = active ? QColor(238, 240, 255) : hover ? text : muted;
            if (open > 0.02f) { // icon fades in above the label
                p.setOpacity(open);
                drawModeIcon(p, QRectF(item.center().x() - 16, item.top() + 12, 32, 32), personas[i].id, ink);
                p.setOpacity(1.0);
            }
            p.setFont(makeNodeFont(8.5f, QFont::DemiBold)); // one weight: no size jumps when a mode is chosen
            p.setPen(ink);
            // the label glides from the middle of the closed tab to the bottom of the open one
            const double labelY = item.center().y() + (item.bottom() - 16.0 - item.center().y()) * open;
            QString label = QString::fromStdString(personas[i].label);
            if (open < 0.5f) {
                if (label == "Developer") label = "Dev";
                else if (label == "YouTube") label = "YT";
            }
            p.drawText(QRectF(item.left(), labelY - 10.0, item.width(), 20.0), Qt::AlignCenter, UI::I18n::text(label));
        }        p.restore();

        // the tab that opens / closes the icon view
        const auto tab = layout.modesToggle();
        const bool tabHover = hovered == Canvas::ChatLayout::ModesToggle;
        p.setPen(Qt::NoPen);
        p.setBrush(tabHover ? UI::Theme::color(29, 77, 101) : panel);
        p.drawRoundedRect(tab, 6.0, 6.0);
        drawIcon(p, tab, layout.modesCollapsed ? UI::IconType::ChevronDown : UI::IconType::ChevronUp, tabHover ? text : muted, 12);
    }

    // 2. Flash / Pro: drawn in the node header (see paintChatHeaderSwitch); only when the header wrapped it sits here.
    if (!layout.switchInHeader)
        paintChatModelSwitch(p, node);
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
        // One centred group: the icon of the current mode, its title and the hint, aligned on the list's axis.
        const float iconSize = std::clamp(float(std::min(msgListRect.width(), msgListRect.height())) * 0.18f, 40.0f, 96.0f);
        const float titleH = 24.0f, tipH = 36.0f, gap = 14.0f;
        const float groupH = iconSize + gap + titleH + 6.0f + tipH;
        const float y0 = float(msgListRect.center().y()) - groupH / 2.0f;
        const float cx = float(msgListRect.center().x());
        drawModeIcon(p, QRectF(cx - iconSize / 2, y0, iconSize, iconSize), state.style, muted);
        p.setFont(makeNodeFont(10.5f, QFont::DemiBold));
        p.setPen(muted);
        p.drawText(QRectF(msgListRect.left(), y0 + iconSize + gap, contentW, titleH), Qt::AlignHCenter | Qt::AlignVCenter,
                   UI::I18n::text(QString::fromStdString(state.style).toUpper() + " CHAT"));
        p.setFont(makeNodeFont(8.0f));
        p.drawText(QRectF(msgListRect.left() + 24.0f, y0 + iconSize + gap + titleH + 6.0f, contentW - 48.0f, tipH), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                   UI::I18n::text("Type your query below or connect an upstream text node."));
        return;
    }

    p.save();
    p.setClipRect(msgListRect.adjusted(2, 2, -2, -2));
    const QFont bodyFont = makeNodeFont(8.0f);
    auto measured = measureMessages(node.getId(), cachedState.hash, state, contentW);
    float totalH = 0.0f;
    for (auto& mm : measured) {
        const float bX = mm.isUser ? float(msgListRect.right()) - 8.0f - mm.w : float(msgListRect.left()) + 8.0f;
        mm.rect = QRectF(bX, 0.0f, mm.w, mm.h);
        totalH += mm.h + 6.0f;
    }    if (node.isGenerating()) totalH += 28.0f;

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

