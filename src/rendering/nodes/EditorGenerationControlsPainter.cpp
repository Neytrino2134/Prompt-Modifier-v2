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
    // Two favourite-model buttons on the left (one per provider), a compact model menu button on the right.
    bool modelIsFavorite = false;
    for (int i = 0; i < 2; ++i) {
        const auto favorite = QString::fromStdString(Canvas::ImageEditorLayout::favoriteModel(node, i == 1));
        const bool active = model == favorite;
        modelIsFavorite = modelIsFavorite || active;
        const auto rect = layout.favorite(i);
        { // button background spans the full rect; the model icon sits before the label
            p.setPen(Qt::NoPen);
            p.setBrush(active ? state.darken(state.violet(), node.getHoveredEditorControl() == 8 + i) : node.getHoveredEditorControl() == 8 + i ? UI::Theme::color(46, 52, 98) : UI::Theme::color(24, 36, 52));
            p.drawRoundedRect(QRectF(rect.left(), rect.top(), 32, rect.height()), 7, 7);
            p.drawRect(QRectF(rect.left() + 20, rect.top(), 14, rect.height()));
            state.button(rect.adjusted(24, 0, 0, 0), Services::Models::label(favorite), 8 + i, active, true, 0, 1);
            state.icon(QRectF(rect.left() + 8, rect.center().y() - 8, 16, 16), UI::modelIcon(favorite), QColor(active ? 230 : 140, active ? 248 : 200, 255));
        }
    }
    state.button(layout.model(), p.fontMetrics().elidedText(modelIsFavorite ? QString::fromUtf8("Models") : modelLabel, Qt::ElideRight, int(layout.model().width() - 34)) + "  ▾", 0, !modelIsFavorite, true, 0, 1);
    for (int kind = 0; kind < (layout.openai ? 3 : 2); ++kind) {
        const bool quality = kind == 2, resolution = kind == 1;
        const auto box = quality ? layout.qualityPanel() : resolution ? layout.resolutionPanel() : layout.ratioPanel();
        state.panel(box);
        p.setPen(UI::Theme::color(167, 190, 218));
        p.setFont(QFont("Segoe UI", 9, QFont::DemiBold));
        const auto current = quality ? QString::fromStdString(node.getQuality().empty() ? "high" : node.getQuality())
                                     : QString::fromStdString(resolution ? node.getResolution() : node.getAspectRatio());
        const QString title = layout.openai ? (quality ? "Quality · " : resolution ? "Res · " : "Ratio · ")
                                            : (resolution ? "Resolution · " : "Aspect Ratio · ");
        const float titleShift = 0.f;
        p.drawText(box.adjusted(12 + titleShift, 5, -44, -57), Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(UI::I18n::text(title + current), Qt::ElideRight, int(box.width() - 56 - titleShift)));
        if (quality) {
            state.button(layout.moreQuality(), "···", 4);
            const QStringList values = {"auto", "low", "medium", "high"};
            const auto supported = Services::Models::qualities(model);
            for (int i = 0; i < 4; ++i)
                state.button(layout.qualityQuick(i), values[i], 150 + i, current == values[i], supported.contains(values[i]), 0, 1);
            continue;
        }
        state.button(layout.more(resolution), "···", resolution ? 2 : 1);
        const auto choices =
            resolution ? Canvas::ImageEditorLayout::quickResolutions : Canvas::ImageEditorLayout::quickRatios;
        const auto supported =
            resolution ? Services::Models::resolutions(model) : Services::Models::ratios(model);
        for (int i = 0; i < 4; ++i) {
            const bool ok = supported.contains(choices[i]);
            state.button(layout.quick(resolution, i), choices[i], (resolution ? 20 : 10) + i,
                         current == choices[i], ok, 16, 1);
            state.presetIcon(layout.quick(resolution, i), choices[i], resolution, ok);
        }
    }
    if (layout.thinking) { // Nano Banana 2.1: thinking level and Google Search grounding
        const auto title = [&](const QRectF &box, const QString &text) {
            state.panel(box);
            p.setPen(UI::Theme::color(167, 190, 218));
            p.setFont(QFont("Segoe UI", 9, QFont::DemiBold));
            p.drawText(box.adjusted(12, 5, -12, -57), Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(UI::I18n::text(text), Qt::ElideRight, int(box.width() - 24)));
        };
        auto level = QString::fromStdString(node.getProperty("gemini_thinking", ""));
        if (level.isEmpty())
            level = "medium"; // API default
        static const QStringList levels = {"minimal", "medium", "high"}, labels = {"Minimal", "Medium", "High"};
        title(layout.thinkingPanel(), "Thinking mode · " + labels.value(std::max(0, int(levels.indexOf(level)))));
        for (int i = 0; i < 3; ++i)
            state.button(layout.thinkingQuick(i), labels[i], 160 + i, level == levels[i], true, 0, 1);
        const bool search = node.getProperty("gemini_search", "0") == "1";
        title(layout.searchPanel(), QString("Web search · ") + (search ? "On" : "Off"));
        state.button(layout.searchQuick(0), "Off", 170, !search, true, 0, 1);
        state.button(layout.searchQuick(1), "On", 171, search, true, 0, 1);
    }
    {   // Auto Download: a floppy icon and the switch; the title lives in the tooltip.
        const QRectF rect = layout.option(0);
        state.panel(rect);
        if (node.getHoveredEditorControl() == 3) {
            p.setBrush(UI::Theme::color(26, 49, 66));
            p.drawRoundedRect(rect, 9, 9);
        }
        const bool on = node.isAutoDownload();
        state.icon(QRectF(rect.left() + 10, rect.center().y() - 10, 20, 20), UI::IconType::Save,
                   on ? UI::Theme::violet().lighter(135) : UI::Theme::color(148, 163, 184));
        const float prog = ToggleAnimationManager::instance().progress(node.getId(), 3, on);
        const QRectF track(rect.right() - 56, rect.center().y() - 12, 44, 24);
        p.setPen(Qt::NoPen);
        const QColor violet = UI::Theme::violet(); // option switches share one violet accent
        p.setBrush(QColor(int(53 + (violet.red() - 53) * prog), int(69 + (violet.green() - 69) * prog), int(91 + (violet.blue() - 91) * prog)));
        p.drawRoundedRect(track, 12, 12);
        p.setBrush(UI::Theme::color(231, 241, 253));
        p.drawEllipse(QRectF(track.x() + 3.0f + prog * 20.0f, track.y() + 3, 18, 18));
    }
    // While busy the button is locked: grey background, text stays white.
    // Label: Generate Images / Run Selected (Sequence mode), with "(Batch)" and an emerald fill in Batch API mode.
    const bool batchRun = node.isBatchApiMode(), sequenceRun = node.isSequenceMode();
    const QString runLabel = node.isGenerating() ? QString("Generating…")
        : sequenceRun ? (batchRun ? "Run Selected (Batch)" : "Run Selected")
                      : (batchRun ? "Generate Images (Batch)" : "Generate Images");
    // Sequence mode with no image checked: nothing to run, the button is grey and inactive.
    const bool nothingSelected = sequenceRun && !node.isGenerating() && Canvas::ImageEditorLayout::selectedInputCount(node) == 0;
    state.button(layout.run(), runLabel, 6, true, !node.isGenerating() && !nothingSelected, 0,
                 node.isGenerating() ? 2 : nothingSelected ? 4 : batchRun ? 3 : 0);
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
}
} // namespace Rendering::Nodes
