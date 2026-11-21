#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "NodeEntity.h"
#include "NodeHeaderLayout.h"
#include "rendering/ToggleAnimationManager.h"
#include <QRectF>
#include <algorithm>

namespace Canvas {
// Geometry of the AI Chat node, shared by painting, pointer hit testing, the wheel and the input field.
struct ChatLayout {
    enum Control {
        Flash = 10, Pro = 11,                       // model switch (node header)
        Paste = 20, Attach = 21, Search = 22, Send = 23, // composer buttons
        Clear = 24,                                 // clear conversation
        ModesToggle = 30,                           // tab that opens / closes the icon view of the mode panel
        PersonaBase = 100                           // + persona index
    };
    static constexpr float kBarH = 40.f, kExpandedBarH = 92.f, kSwitchW = 136.f, kComposerH = 104.f, kHandleH = 18.f;
    static constexpr int kPersonaAnim = 9410, kModelAnim = 9412; // each uses two ids (+0 / +1) so a new move restarts cleanly
    // Position of a sliding highlight: moves from the stored start towards `target` while the move animates.
    static float slide(const NodeEntity& node, const char* fromKey, const char* parityKey, int baseAnim, float target) {
        const float from = float(std::atof(node.getProperty(fromKey, std::to_string(target)).c_str()));
        const int anim = baseAnim + (node.getProperty(parityKey, "0") == "1" ? 1 : 0);
        const float t = Rendering::ToggleAnimationManager::instance().progress(node.getId(), anim, true);
        return from + (target - from) * t;
    }
    float nw, nh, contentW, top;
    bool modesCollapsed;
    float modesProgress; // 0: text only .. 1: text with icons (animated)
    bool switchInHeader; // the Flash / Pro switch sits in the node header (body fallback when the header wraps)
    QRectF headerSwitch;
    explicit ChatLayout(const NodeEntity& node) {
        nw = node.getBounds().width;
        nh = node.getBounds().height;
        contentW = nw - 20.f;
        top = node.getHeaderHeight() + 6.f;
        modesCollapsed = node.getProperty("chat_modes_collapsed", "1") == "1";
        modesProgress = Rendering::ToggleAnimationManager::instance().progress(node.getId(), 9300, !modesCollapsed);
        const NodeHeaderLayout header(nw, node.headerHostControls());
        switchInHeader = header.singleRow() && !NodePresentation::simple();
        if (switchInHeader) {
            const float x = float(header.button(header.toolsHidden ? NodeHeaderLayout::toolsToggleId : 9).left()) - 14.f - kSwitchW;
            headerSwitch = {x, 10.f + (header.size() - 26.f) / 2.f, kSwitchW, 26.f};
        }
    }
    // One panel for the modes: only text when closed, text with icons when open.
    float panelHeight() const { return kBarH + (kExpandedBarH - kBarH) * modesProgress; }
    QRectF personaPanel() const { return {10.f, top, contentW, panelHeight()}; }
    QRectF personaItem(int index, int count) const {
        const auto panel = personaPanel();
        const float w = (float(panel.width()) - 6.f) / float(std::max(1, count));
        return {panel.x() + 3.f + index * w, panel.y() + 3.f, w, panel.height() - 6.f};
    }
    // Tab under the panel that expands it (and folds it back).
    QRectF modesToggle() const { const auto panel = personaPanel(); return {panel.center().x() - 20.f, panel.bottom() + 1.f, 40.f, kHandleH}; }
    float bodyTop() const { return float(personaPanel().bottom()) + kHandleH + 2.f; }
    QRectF infoRow() const { return {10.f, bodyTop() + 4.f, contentW, 26.f}; }
    QRectF clearButton() const { const auto r = infoRow(); return {r.right() - 26.f, r.y(), 26.f, r.height()}; }
    // Flash / Pro switch: in the header, or at the right of the model row when the header has wrapped.
    QRectF modelSwitch() const {
        if (switchInHeader) return headerSwitch;
        const auto r = infoRow();
        return {r.right() - 32.f - kSwitchW, r.y(), kSwitchW, r.height()};
    }
    QRectF modelButton(bool pro) const {
        const auto sw = modelSwitch();
        const float w = (float(sw.width()) - 6.f) / 2.f;
        return {sw.x() + 2.f + (pro ? w + 2.f : 0.f), sw.y() + 2.f, w, sw.height() - 4.f};
    }
    QRectF composer() const { return {10.f, nh - kComposerH - 12.f, contentW, kComposerH}; }
    QRectF inputField() const { const auto c = composer(); return {c.x() + 4.f, c.y() + 4.f, c.width() - 44.f, c.height() - 8.f}; }
    QRectF composerButton(int index) const { const auto c = composer(); return {c.right() - 36.f, c.y() + 6.f + index * 24.f, 30.f, 20.f}; } // 0 paste, 1 attach, 2 search, 3 send
    QRectF messages() const {
        const float y = float(infoRow().bottom()) + 6.f;
        return {10.f, y, contentW, float(composer().y()) - 6.f - y};
    }
    int hit(QPointF p, int personaCount, bool hasMessages) const {
        if (modelButton(false).contains(p)) return Flash;
        if (modelButton(true).contains(p)) return Pro;
        if (modesToggle().contains(p)) return ModesToggle;
        for (int i = 0; i < personaCount; ++i)
            if (personaItem(i, personaCount).contains(p)) return PersonaBase + i;
        if (hasMessages && clearButton().contains(p)) return Clear;
        for (int i = 0; i < 4; ++i)
            if (composerButton(i).contains(p)) return Paste + i;
        return -1;
    }
};
}
