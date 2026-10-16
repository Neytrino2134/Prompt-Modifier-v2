#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "canvas/NodeLayout.h"
#include "core/text/TextNodeStates.h"
#include <QFile>

namespace Rendering::Nodes {

void paintPromptSanitizer(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto *textController = context.textController;
    const float nw = context.width;
    const float nh = context.height;

    auto fields = Canvas::NodeLayout::getTextFields(node);
    QRectF boxRect;
    for (const auto &f : fields) {
        if (f.fieldKey == "content")
            boxRect = f.bounds;
    }

    // Copy button at top-right of box
    QRectF copyBtnRect(nw - 32.0f, boxRect.top() + 4.0f, 18.0f, 18.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
    p.setFont(makeNodeFont(8.0f, QFont::Normal));
    p.setPen(Qt::white);
    p.drawText(copyBtnRect, Qt::AlignCenter, UI::I18n::text("📋"));

    // Render content text field
    renderNodeTextField(p, node, "content", textController);

    // Bottom Sanitize Button
    float btnY = nh - 42.0f;
    float btnH = 32.0f;
    QRectF sanBtnRect(12.0f, btnY, nw - 24.0f, btnH);

    bool isBusy = (node.getProperty("is_sanitizing", "false") == "true");
    p.setPen(Qt::NoPen);
    p.setBrush(isBusy ? UI::Theme::color(71, 85, 105) : UI::Theme::color(8, 145, 178));
    p.drawRoundedRect(sanBtnRect, 5.0, 5.0);
    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(sanBtnRect, Qt::AlignCenter, UI::I18n::text(isBusy ? "⏳ Sanitizing..." : "🛡️ Sanitize Prompt"));
}

} // namespace Rendering::Nodes
