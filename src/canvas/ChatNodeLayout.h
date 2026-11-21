#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "NodeEntity.h"
#include <QRectF>
#include <algorithm>

namespace Canvas {
// Geometry of the AI Chat node, shared by painting, pointer hit testing, the wheel and the input field.
struct ChatLayout {
    enum Control {
        Flash = 10, Pro = 11,                       // model switch
        Paste = 20, Attach = 21, Search = 22, Send = 23, // composer buttons
        Clear = 24,                                 // clear conversation
        PersonaBase = 100                           // + persona index
    };
    static constexpr float kBarH = 30.f, kModelW = 118.f, kComposerH = 104.f;
    float nw, nh, contentW, top;
    explicit ChatLayout(const NodeEntity& node) {
        nw = node.getBounds().width;
        nh = node.getBounds().height;
        contentW = nw - 20.f;
        top = node.getHeaderHeight() + 6.f;
    }
    QRectF personaBar() const { return {10.f, top, contentW - kModelW - 8.f, kBarH}; }
    QRectF personaItem(int index, int count) const {
        const auto bar = personaBar();
        const float w = float(bar.width()) / float(std::max(1, count));
        return {bar.x() + index * w, bar.y() + 2.f, w, bar.height() - 4.f};
    }
    QRectF modelBar() const { return {10.f + contentW - kModelW, top, kModelW, kBarH}; }
    QRectF modelButton(bool pro) const {
        const auto bar = modelBar();
        const float w = (float(bar.width()) - 6.f) / 2.f;
        return {bar.x() + 2.f + (pro ? w + 2.f : 0.f), bar.y() + 2.f, w, bar.height() - 4.f};
    }
    QRectF infoRow() const { return {10.f, top + kBarH + 6.f, contentW, 22.f}; }
    QRectF clearButton() const { const auto r = infoRow(); return {r.right() - 24.f, r.y(), 24.f, r.height()}; }
    QRectF composer() const { return {10.f, nh - kComposerH - 12.f, contentW, kComposerH}; }
    QRectF inputField() const { const auto c = composer(); return {c.x() + 4.f, c.y() + 4.f, c.width() - 44.f, c.height() - 8.f}; }
    QRectF composerButton(int index) const { const auto c = composer(); return {c.right() - 36.f, c.y() + 6.f + index * 24.f, 30.f, 20.f}; } // 0 paste, 1 attach, 2 search, 3 send
    QRectF messages() const {
        const float y = float(infoRow().bottom()) + 6.f;
        return {10.f, y, contentW, float(composer().y()) - 6.f - y};
    }
    int hit(QPointF p, int personaCount, bool hasMessages) const {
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
