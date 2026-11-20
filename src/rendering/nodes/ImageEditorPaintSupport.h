#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "canvas/ImageEditorLayout.h"
#include "services/ModelCatalog.h"
#include "NodePaintPrimitives.h"
#include "NodeButtonText.h"
#include "rendering/ToggleAnimationManager.h"
#include "canvas/EditorCanvasPaging.h"
#include "services/PreviewImageCache.h"
#include <QPainterPath>
#include <QFile>
#include "app/VectorIcons.h"
#include <QSvgRenderer>

#include "canvas/ImageEditorLayout.h"
#pragma once
namespace Rendering::Nodes {
struct ImageEditorPaintContext {
    const NodePaintContext &context;
    QPainter &p;
    const Canvas::NodeEntity &node;
    Canvas::ImageEditorLayout layout;
    float leftX, leftW, rightX, rightW, contentY;
    explicit ImageEditorPaintContext(const NodePaintContext &context)
        : context(context), p(context.painter), node(context.node), layout(node), leftX(layout.leftX),
          leftW(layout.leftW), rightX(layout.rightX), rightW(layout.rightW), contentY(layout.contentY) {}
    void panel(QRectF rect) const {
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(18, 29, 43));
        p.drawRoundedRect(rect, 9, 9);
    }
    void icon(QRectF rect,UI::IconType type,QColor color=UI::Theme::primary())const {
        auto svg=UI::VectorIcons::getSvgTemplate(type);svg.replace("COLOR",color.name());QSvgRenderer renderer(svg.toUtf8());
        renderer.render(&p,QRectF(qRound(rect.center().x())-8,qRound(rect.center().y())-8,16,16));
    }
    void iconButton(QRectF rect,UI::IconType type,int id)const {
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::button(node.getHoveredEditorControl()==id?QColor(29,77,101):QColor(24,36,52)));p.drawRoundedRect(rect,4,4);icon(rect,type);
    }

    // Preset icon: outlined white frame in the ratio's proportions (ratio presets) or the resolution icon.
    void presetIcon(QRectF rect, const QString &value, bool resolution, bool enabled = true) const {
        const QColor color = enabled ? QColor(255, 255, 255) : UI::Theme::color(78, 94, 113);
        if (resolution) { icon(QRectF(rect.left() + 8, rect.center().y() - 8, 16, 16), UI::IconType::Resolution, color); return; }
        const auto parts = value.split(':');
        const double w = parts.value(0).toDouble(), h = parts.value(1).toDouble(), aspect = w > 0 && h > 0 ? w / h : 1.;
        const double box = 13, rw = aspect >= 1 ? box : box * aspect, rh = aspect >= 1 ? box / aspect : box;
        const QPointF c(rect.left() + 16, rect.center().y());
        p.setPen(QPen(color, 1.5, value == "Auto" ? Qt::DashLine : Qt::SolidLine));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(c.x() - rw / 2, c.y() - rh / 2, rw, rh), 2.5, 2.5);
    }

    // tone 0: blue selection (Generate button, tabs); 1: soft emerald selection for option toggles, so they
    // never merge with the Generate button; 2: Generate button while busy (greyed background, white text).
    static QColor emerald() { return UI::Theme::emerald(); } // #0d9488
    static QColor violet() { return UI::Theme::violet(); }   // #6366f1
    // Selected / coloured buttons get darker under the cursor.
    static QColor darken(const QColor& color, bool hover) { return hover ? color.darker(118) : color; }
    // tone 4: Generate button that cannot run now (nothing selected): flat grey, dim text.
    void button(QRectF rect, QString label, int id, bool checked = false, bool enabled = true, float textInset = 0, int tone = 0) const {
        const bool hover = node.getHoveredEditorControl() == id && enabled;
        p.setPen(Qt::NoPen);
        p.setBrush(tone == 2 ? UI::Theme::color(64, 74, 89)
                   : tone == 4 ? UI::Theme::color(44, 54, 68)
                   : tone == 3 ? darken(emerald(), hover) // Generate in Batch API mode
                   : checked ? darken(tone == 1 ? violet() : UI::Theme::color(0, 126, 174), hover)
                   : hover ? (tone == 1 ? UI::Theme::color(46, 52, 98) : UI::Theme::color(29, 77, 101)) : UI::Theme::color(24, 36, 52));
        p.drawRoundedRect(rect, 7, 7);
        p.setPen(tone == 2 ? QColor(255, 255, 255)
                 : tone == 4 ? UI::Theme::color(126, 140, 160)
                 : enabled ? (checked && tone == 1 ? QColor(238, 240, 255) : QColor(checked ? 230 : 195, checked ? 248 : 216, 255))
                           : UI::Theme::color(78, 94, 113));
        p.setFont(QFont("Segoe UI", 9, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(7 + textInset, 0, -7, 0), UI::I18n::text(label), hover);
    }

    void toggle(QRectF rect, QString title, QString subtitle, int id, bool on) const {
        panel(rect);
        if (node.getHoveredEditorControl() == id) {
            p.setBrush(UI::Theme::color(26, 49, 66));
            p.drawRoundedRect(rect, 9, 9);
        }
        p.setFont(QFont("Segoe UI", 10, QFont::DemiBold));
        p.setPen(UI::Theme::color(217, 231, 249));
        p.drawText(rect.adjusted(12, 4, -66, -24), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text(title));
        p.setFont(QFont("Segoe UI", 8));
        p.setPen(UI::Theme::color(130, 153, 180));
        p.drawText(rect.adjusted(12, 28, -12, -3), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text(subtitle));
        const float prog = ToggleAnimationManager::instance().progress(node.getId(), id, on);
        QRectF track(rect.right() - 56, rect.top() + 12, 44, 24);
        p.setPen(Qt::NoPen);
        // Batch API (id 30) is emerald; every other option switch (Sequence mode, ...) is violet.
        const QColor onColor = id == 30 ? UI::Theme::emerald() : UI::Theme::violet();
        const int r = static_cast<int>(53 + (onColor.red() - 53) * prog);
        const int g = static_cast<int>(69 + (onColor.green() - 69) * prog);
        const int b = static_cast<int>(91 + (onColor.blue() - 91) * prog);
        p.setBrush(QColor(r, g, b));
        p.drawRoundedRect(track, 12, 12);
        p.setBrush(UI::Theme::color(231, 241, 253));
        const float thumbX = track.x() + 3.0f + prog * 20.0f;
        p.drawEllipse(QRectF(thumbX, track.y() + 3, 18, 18));
    }

    void drawPage(float x, float y, bool output) const {
        p.setPen(UI::Theme::color(148, 163, 184));
        icon(Canvas::EditorCanvasPaging::previous(x,y),UI::IconType::ChevronLeft);
        icon(Canvas::EditorCanvasPaging::next(x,y),UI::IconType::ChevronRight);
        p.drawText(Canvas::EditorCanvasPaging::label(x, y), Qt::AlignCenter, UI::I18n::text(QString("%1 / %2")
                       .arg(Canvas::EditorCanvasPaging::page(node, output) + 1)
                       .arg(Canvas::EditorCanvasPaging::pageCount(node, output))));
    }
    void scrollBar(bool output)const {
        if (Canvas::EditorCanvasPaging::pageCount(node,output) <= 1) return;
        const auto track=layout.scrollTrack(output);
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(24,36,52));p.drawRoundedRect(track,4,4);
        p.setBrush(Canvas::EditorCanvasPaging::pageCount(node,output)>1?UI::Theme::color(80,151,177):UI::Theme::color(51,65,85));
        p.drawRoundedRect(Canvas::EditorCanvasPaging::scrollThumb(node,output),4,4);
    }
};
void paintEditorInputPanel(const ImageEditorPaintContext &state);
void paintEditorOutputToolbar(const ImageEditorPaintContext &state);
void paintEditorGenerationControls(const ImageEditorPaintContext &state);
void paintEditorOutputGallery(const ImageEditorPaintContext &state);
} // namespace Rendering::Nodes
