#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "ImageEditorPaintSupport.h"
namespace Rendering::Nodes {
void paintEditorGenerationControls(const ImageEditorPaintContext &state) {
    auto &p = state.p;
    const auto &node = state.node;
    const auto &layout = state.layout;
    const float rightW = state.rightW;
    const float botCtrlY = layout.controlsY;
    const auto model = QString::fromStdString(node.getModel());
    QString modelLabel = model;
    for (const auto &entry : Services::Models::images())
        if (entry.id == model)
            modelLabel = entry.label;
    state.panel(layout.model());
    state.button(layout.model(), "", 0);
    p.setPen(UI::Theme::color(222, 238, 255));
    p.setFont(QFont("Segoe UI", 12, QFont::DemiBold));
    p.drawText(layout.model().adjusted(14, 5, -32, -26), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text(p.fontMetrics().elidedText(modelLabel, Qt::ElideRight, int(rightW - 46))));
    p.setFont(QFont("Segoe UI", 8));
    p.setPen(UI::Theme::color(139, 167, 195));
    p.drawText(layout.model().adjusted(14, 29, -32, -3), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text(model));
    p.setPen(UI::Theme::color(80, 210, 245));
    p.drawText(layout.model().adjusted(rightW - 28, 0, -8, 0), Qt::AlignCenter, UI::I18n::text("›"));
    for (bool resolution : {false, true}) {
        const auto box = resolution ? layout.resolutionPanel() : layout.ratioPanel();
        state.panel(box);
        p.setPen(UI::Theme::color(167, 190, 218));
        p.setFont(QFont("Segoe UI", 9, QFont::DemiBold));
        const auto current =
            QString::fromStdString(resolution ? node.getResolution() : node.getAspectRatio());
        p.drawText(box.adjusted(12, 5, -44, -57), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text((resolution ? QString("Resolution · ") : QString("Aspect Ratio · ")) + current));
        state.button(layout.more(resolution), "···", resolution ? 2 : 1);
        const auto choices =
            resolution ? Canvas::ImageEditorLayout::quickResolutions : Canvas::ImageEditorLayout::quickRatios;
        const auto supported =
            resolution ? Services::Models::resolutions(model) : Services::Models::ratios(model);
        for (int i = 0; i < 4; ++i)
            state.button(layout.quick(resolution, i), choices[i], (resolution ? 20 : 10) + i,
                         current == choices[i], supported.contains(choices[i]));
    }
    state.toggle(layout.option(0), "Auto Download", "Save generated images", 3, node.isAutoDownload());
    if (layout.openai) state.button(layout.option(1), "Quality  ›", 4);
    const auto provider = node.getProperty("provider", "gemini");
    state.button(layout.option(2),
                 provider == "openai"  ? "OpenAI  ›"
                 : provider == "comfy" ? "ComfyUI  ›"
                                       : "Google  ›",
                 5);
    state.button(layout.run(), node.isGenerating() ? "Generating…" : "Generate Images", 6, true,
                 !node.isGenerating());
    if (!node.isGenerating()) {
        const auto rect = layout.run();
        const QPointF origin(rect.left() + 17, rect.center().y());
        QPainterPath play;
        play.moveTo(origin + QPointF(0, -7));
        play.lineTo(origin + QPointF(11, 0));
        play.lineTo(origin + QPointF(0, 7));
        play.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(230, 248, 255));
        p.drawPath(play);
    }
    state.button(layout.clear(), "×", 7);
}
} // namespace Rendering::Nodes
