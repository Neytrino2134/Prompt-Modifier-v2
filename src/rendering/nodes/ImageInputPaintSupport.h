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
// Small vector glyphs for the Multiple Frames controls: 1 frame crop, 2 N-gon crop, 3 grid of a rows x b columns.
inline void paintInputGlyph(QPainter &p, const QRectF &box, int kind, int a, int b, const QColor &color) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const QPointF c = box.center();
    if (kind == 1) {
        const double s = 7, l = 4;
        const QRectF r(c.x() - s, c.y() - s, 2 * s, 2 * s);
        p.drawPolyline(QPolygonF({{r.left(), r.top() + l}, r.topLeft(), {r.left() + l, r.top()}}));
        p.drawPolyline(QPolygonF({{r.right() - l, r.top()}, r.topRight(), {r.right(), r.top() + l}}));
        p.drawPolyline(QPolygonF({{r.right(), r.bottom() - l}, r.bottomRight(), {r.right() - l, r.bottom()}}));
        p.drawPolyline(QPolygonF({{r.left() + l, r.bottom()}, r.bottomLeft(), {r.left(), r.bottom() - l}}));
        p.drawRect(QRectF(c.x() - 2.5, c.y() - 2.5, 5, 5));
    } else if (kind == 2) {
        const QPolygonF poly{{c.x() - 7, c.y() - 2.5}, {c.x() - 2.5, c.y() - 7.5}, {c.x() + 6, c.y() - 5},
                             {c.x() + 7.5, c.y() + 3.5}, {c.x() - 2, c.y() + 7.5}};
        p.drawPolygon(poly);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        for (const auto &pt : poly)
            p.drawEllipse(pt, 1.9, 1.9);
    } else if (kind == 4 || kind == 5) { // aspect ratio a:b / full image
        if (kind == 5) {
            const QRectF r(c.x() - 8, c.y() - 6.5, 16, 13);
            p.drawRoundedRect(r, 2, 2);
            p.setPen(QPen(color, 1.0, Qt::DotLine));
            p.drawRect(r.adjusted(3, 3, -3, -3));
        } else {
            const double scale = std::min(16.0 / a, 14.0 / b);
            p.drawRoundedRect(QRectF(c.x() - a * scale / 2, c.y() - b * scale / 2, a * scale, b * scale), 2, 2);
        }
    } else if (kind == 3) {
        const QRectF r(c.x() - 7.5, c.y() - 6.5, 15, 13);
        p.drawRoundedRect(r, 2, 2);
        p.setPen(QPen(color, 1.1));
        for (int i = 1; i < b; ++i)
            p.drawLine(QPointF(r.left() + r.width() * i / b, r.top()), QPointF(r.left() + r.width() * i / b, r.bottom()));
        for (int i = 1; i < a; ++i)
            p.drawLine(QPointF(r.left(), r.top() + r.height() * i / a), QPointF(r.right(), r.top() + r.height() * i / a));
    }
    p.restore();
}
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
        p.setBrush(checked ? (hover ? activeColor.darker(118) : activeColor) : hover ? UI::Theme::color(29, 77, 101) : UI::Theme::color(24, 36, 52));
        p.drawRoundedRect(rect, 6.0, 6.0);
        p.setPen(enabled ? (checked ? UI::Theme::color(255, 255, 255) : UI::Theme::color(222, 238, 255)) : UI::Theme::color(78, 94, 113));
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(6, 0, -6, 0), UI::I18n::text(text), hover);
    }
    // Button with a vector glyph: alone and centred without text, otherwise before the text.
    void glyphButton(QRectF rect, const QString &text, int id, bool checked, int kind, int a = 0, int b = 0,
                     const QColor &activeColor = UI::Theme::color(0, 126, 174)) const {
        const bool hover = node.getHoveredEditorControl() == id;
        p.setPen(Qt::NoPen);
        p.setBrush(checked ? (hover ? activeColor.darker(118) : activeColor) : hover ? UI::Theme::color(29, 77, 101) : UI::Theme::color(24, 36, 52));
        p.drawRoundedRect(rect, 6.0, 6.0);
        const QColor ink = checked ? UI::Theme::color(255, 255, 255) : UI::Theme::color(222, 238, 255);
        if (text.isEmpty()) {
            paintInputGlyph(p, rect, kind, a, b, ink);
            return;
        }
        paintInputGlyph(p, QRectF(rect.left() + 6, rect.top(), 18, rect.height()), kind, a, b, ink);
        p.setPen(ink);
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(24, 0, -6, 0), UI::I18n::text(text), hover);
    }
};
void paintImageInputModes(const ImageInputPaintContext &state);
void paintImageInputPreview(const ImageInputPaintContext &state);
void paintImageInputSettings(const ImageInputPaintContext &state);
void paintImageInputOptions(const ImageInputPaintContext &state);
} // namespace Rendering::Nodes
