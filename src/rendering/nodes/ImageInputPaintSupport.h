#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "NodeButtonText.h"
#include "canvas/ImageInputLayout.h"
#include "rendering/ToggleAnimationManager.h"
#include <QPainterPath>
#include <QFile>
#include "services/PreviewImageCache.h"

#include "canvas/ImageInputLayout.h"
#pragma once
namespace Rendering::Nodes {
struct ImageInputPaintContext {
    const NodePaintContext &context;
    QPainter &p;
    const Canvas::NodeEntity &node;
    Canvas::ImageInputLayout layout;
    int curMode, rows, cols, totalAssets;
    explicit ImageInputPaintContext(const NodePaintContext &context)
        : context(context), p(context.painter), node(context.node), layout(node),
          curMode(node.getImageInputMode()), rows(node.getGridRows()), cols(node.getGridCols()),
          totalAssets(curMode == 3   ? rows * cols + (node.isIncludeOriginal() ? 1 : 0)
                      : curMode == 4 ? int(node.getBatchFiles().size())
                                     : 1) {}
    void panel(QRectF rect, const QColor &bg = UI::Theme::color(18, 29, 43)) const {
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(rect, 8.0, 8.0);
    }

    void button(QRectF rect, const QString &text, int id, bool checked = false, bool enabled = true,
                const QColor &activeColor = UI::Theme::color(0, 126, 174)) const {
        const bool hover = (node.getHoveredEditorControl() == id) && enabled;
        p.setPen(Qt::NoPen);
        p.setBrush(checked ? activeColor : hover ? UI::Theme::color(29, 77, 101) : UI::Theme::color(24, 36, 52));
        p.drawRoundedRect(rect, 6.0, 6.0);
        p.setPen(enabled ? (checked ? UI::Theme::color(255, 255, 255) : UI::Theme::color(222, 238, 255)) : UI::Theme::color(78, 94, 113));
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(6, 0, -6, 0), UI::I18n::text(text), hover);
    }
};
void paintImageInputModes(const ImageInputPaintContext &state);
void paintImageInputPreview(const ImageInputPaintContext &state);
void paintImageInputSettings(const ImageInputPaintContext &state);
void paintImageInputOptions(const ImageInputPaintContext &state);
} // namespace Rendering::Nodes
