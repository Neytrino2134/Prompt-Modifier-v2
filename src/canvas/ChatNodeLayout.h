#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "NodeEntity.h"
#include "rendering/ToggleAnimationManager.h"
#include <QRectF>
#include <algorithm>

namespace Canvas {
// Geometry of the AI Chat node, shared by painting, pointer hit testing, the wheel and the input field.
struct ChatLayout {
    enum Control {
        Flash = 10, Pro = 11,                       // model switch
        Paste = 20, Attach = 21, Search = 22, Send = 23, // composer buttons
        Clear = 24,                                 // clear conversation
        ModesToggle = 30,                           // tab that opens / closes the icon panel
        PersonaBase = 100,                          // + persona index (text tabs)
        PersonaCardBase = 140                       // + persona index (icon panel)
    };
    static constexpr float kBarH = 40.f, kModelW = 150.f, kComposerH = 104.f, kModesH = 84.f, kHandleH = 18.f;
    float nw, nh, contentW, top;
    bool modesCollapsed;
    float modesProgress; // 0 closed .. 1 open (animated)
    explicit ChatLayout(const NodeEntity& node) {
        nw = node.getBounds().width;
        nh = node.getBounds().height;
        contentW = nw - 20.f;
        top = node.getHeaderHeight() + 6.f;
        modesCollapsed = node.getProperty("chat_modes_collapsed", "1") == "1"; // text-only tabs until expanded
        modesProgress = Rendering::ToggleAnimationManager::instance().progress(node.getId(), 9300, !modesCollapsed);
    }
    QRectF personaBar() const { return {10.f, top, contentW - kModelW - 8.f, kBarH}; }
    QRectF personaItem(int index, int count) const {
        const auto bar = personaBar();
        const float w = float(bar.width()) / float(std::max(1, count));
        return {bar.x() + index * w, bar.y() + 3.f, w, bar.height() - 6.f};
    }
    QRectF modelBar() const { return {10.f + contentW - kModelW, top, kModelW, kBarH}; }
    QRectF modelButton(bool pro) const {
        const auto bar = modelBar();
        const float w = (float(bar.width()) - 8.f) / 2.f;
        return {bar.x() + 3.f + (pro ? w + 2.f : 0.f), bar.y() + 3.f, w, bar.height() - 6.f};
    }
    // The tab under the bars; the panel with big mode icons slides open below it.
    QRectF modesToggle() const { return {10.f + contentW / 2.f - 20.f, top + kBarH + 1.f, 40.f, kHandleH}; }
    float modesHeight() const { return kModesH * modesProgress; }
    QRectF modesPanel() const { return {10.f, top + kBarH + kHandleH + 2.f, contentW, modesHeight()}; }
    QRectF personaCard(int index, int count) const {
        const auto panel = modesPanel();
        const float w = (float(panel.width()) - (count - 1) * 6.f) / float(std::max(1, count));
        return {panel.x() + index * (w + 6.f), panel.y() + 2.f, w, kModesH - 4.f};
    }
    float bodyTop() const { return top + kBarH + kHandleH + 2.f + modesHeight(); }
    QRectF infoRow() const { return {10.f, bodyTop() + 4.f, contentW, 22.f}; }
    QRectF clearButton() const { const auto r = infoRow(); return {r.right() - 24.f, r.y(), 24.f, r.height()}; }
    QRectF composer() const { return {10.f, nh - kComposerH - 12.f, contentW, kComposerH}; }
    QRectF inputField() const { const auto c = composer(); return {c.x() + 4.f, c.y() + 4.f, c.width() - 44.f, c.height() - 8.f}; }
    QRectF composerButton(int index) const { const auto c = composer(); return {c.right() - 36.f, c.y() + 6.f + index * 24.f, 30.f, 20.f}; } // 0 paste, 1 attach, 2 search, 3 send
    QRectF messages() const {
        const float y = float(infoRow().bottom()) + 6.f;
        return {10.f, y, contentW, float(composer().y()) - 6.f - y};
    }
    int hit(QPointF p, int personaCount, bool hasMessages) const {
        if (modesToggle().contains(p)) return ModesToggle;
        if (modesProgress > 0.6f)
            for (int i = 0; i < personaCount; ++i)
                if (personaCard(i, personaCount).contains(p)) return PersonaCardBase + i;
        for (int i = 0; i < personaCount; ++i)
            if (personaItem(i, personaCount).contains(p)) return PersonaBase + i;
        if (modelButton(false).contains(p)) return Flash;
        if (modelButton(true).contains(p)) return Pro;
        if (hasMessages && clearButton().contains(p)) return Clear;
        for (int i = 0; i < 4; ++i)
            if (composerButton(i).contains(p)) return Paste + i;
        return -1;
    }
};
}
