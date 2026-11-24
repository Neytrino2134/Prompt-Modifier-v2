#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "app/VectorIcons.h"
#include "canvas/IconConverterLayout.h"
#include "core/icon/IconConverterState.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include <QFileInfo>
#include <QPainterPath>

namespace Rendering::Nodes {
namespace {
using State = Core::Icon::IconConverterState;

void drawChecker(QPainter& p, const QRectF& box, float cell = 6.0f) {
    p.save();
    QPainterPath clip;
    clip.addRoundedRect(box, 4.0, 4.0);
    p.setClipPath(clip);
    p.fillRect(box, UI::Theme::color(20, 29, 45));
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(31, 43, 62));
    for (float y = box.top(); y < box.bottom(); y += cell)
        for (float x = box.left(); x < box.right(); x += cell)
            if ((int((x - box.left()) / cell) + int((y - box.top()) / cell)) % 2 == 0)
                p.drawRect(QRectF(x, y, cell, cell));
    p.restore();
}

// Pixel-exact for upscaled small sizes, smooth when shrinking.
void drawIcon(QPainter& p, const QImage& image, const QRectF& target) {
    const QSizeF fit = QSizeF(image.size()).scaled(target.size(), Qt::KeepAspectRatio);
    const QRectF rect(target.center().x() - fit.width() / 2, target.center().y() - fit.height() / 2, fit.width(), fit.height());
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, fit.width() < image.width());
    p.drawImage(rect, image);
    p.restore();
}

void panel(QPainter& p, const QRectF& rect) {
    p.setPen(QPen(UI::Theme::color(51, 65, 85, 140), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42, 140));
    p.drawRoundedRect(rect, 5.0, 5.0);
}

void headerStrip(QPainter& p, const QRectF& rect, const QString& title) {
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(rect, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(UI::Theme::color(241, 245, 249));
    p.drawText(rect.adjusted(8, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, title);
}

// Draws a vector icon at the painter's real pixel density (the node is rasterised at a zoom-dependent
// scale), so small icons stay sharp instead of being a small bitmap stretched up.
void crispIcon(QPainter& p, const QRectF& target, UI::IconType icon, const QString& color) {
    const qreal scale = std::max<qreal>(1.0, p.worldTransform().m11());
    const QPixmap pixmap = UI::VectorIcons::getPixmap(icon, std::max(8, int(std::ceil(target.width() * scale))), color);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawPixmap(target, pixmap, QRectF(QPointF(0, 0), QSizeF(pixmap.size())));
    p.restore();
}

void iconButton(QPainter& p, const QRectF& rect, UI::IconType icon, bool hover) {
    p.setPen(Qt::NoPen);
    p.setBrush(hover ? UI::Theme::color(29, 77, 101) : UI::Theme::color(24, 36, 52));
    p.drawRoundedRect(rect, 4.0, 4.0);
    crispIcon(p, rect.adjusted(3, 3, -3, -3), icon, UI::Theme::primary().name());
}

void textButton(QPainter& p, const QRectF& rect, const QString& label, const QColor& fill, const QColor& text, bool bold, bool hover) {
    p.setPen(Qt::NoPen);
    p.setBrush(hover ? fill.lighter(130) : fill);
    p.drawRoundedRect(rect, 5.0, 5.0);
    p.setFont(makeNodeFont(bold ? 8.5f : 8.0f, bold ? QFont::Bold : QFont::DemiBold));
    p.setPen(text);
    p.drawText(rect.adjusted(4, 0, -4, 0), Qt::AlignCenter, p.fontMetrics().elidedText(label, Qt::ElideRight, int(rect.width()) - 8));
}
}

void paintIconConverter(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const Canvas::IconConverterLayout layout(node);
    const auto sizes = Canvas::IconConverterLayout::displaySizes();
    const auto resolved = State::resolveCached(node);
    const int dropHover = QString::fromStdString(node.getProperty("icon_drop_hover", "0")).toInt();
    const bool hasImage = State::hasAnyImage(node);
    const int hovered = node.getHoveredEditorControl();

    // ---- Input Images ----
    headerStrip(p, layout.leftHeader, UI::I18n::text("Input Images"));
    textButton(p, layout.convertButton, UI::I18n::text("Convert from 256"), UI::Theme::color(2, 132, 199), Qt::white, false, hovered == Canvas::IconConverterLayout::Convert);
    iconButton(p, layout.minusButton, UI::IconType::Minus, hovered == Canvas::IconConverterLayout::Minus);
    iconButton(p, layout.plusButton, UI::IconType::Plus, hovered == Canvas::IconConverterLayout::Plus);
    panel(p, layout.leftView);

    int customCount = 0;
    for (int i = 0; i < int(sizes.size()); ++i) {
        const int size = sizes[i];
        const QRectF cell = layout.cells[i];
        const QString path = State::slotPath(node, size);
        const bool explicitImage = !path.isEmpty() && QFileInfo::exists(path);
        const auto slot = resolved.value(size);
        const bool custom = explicitImage || slot.custom;
        customCount += custom ? 1 : 0;

        if (!slot.image.isNull()) {
            drawChecker(p, cell);
            p.save();
            p.setOpacity(custom ? 1.0 : 0.5);
            drawIcon(p, slot.image, cell.adjusted(4, 4, -4, -4));
            p.restore();
        } else {
            // Empty frame: flat background with a plus, like an empty Image Input slot.
            p.setPen(Qt::NoPen);
            p.setBrush(UI::Theme::color(15, 23, 42));
            p.drawRoundedRect(cell, 4.0, 4.0);
            const float plus = float(std::min<qreal>(24.0, cell.width() * 0.3));
            crispIcon(p, QRectF(cell.center().x() - plus / 2, cell.center().y() - plus / 2, plus, plus), UI::IconType::Plus, UI::Theme::primary().name());
        }
        // The copy button owns the frame corner; an empty frame treats that corner as the frame itself.
        const bool overFrame = hovered == 100 + i || (slot.image.isNull() && hovered == Canvas::IconConverterLayout::CopyBase + i);
        const bool cellHover = dropHover == size || overFrame;
        if (overFrame) {  // pointer over the frame: lift its background
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 22));
            p.drawRoundedRect(cell, 4.0, 4.0);
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(cellHover ? UI::Theme::primary() : custom ? UI::Theme::color(56, 189, 248, 160) : UI::Theme::color(51, 65, 85, 140),
                      cellHover ? 2.0 : 1.0, custom || cellHover ? Qt::SolidLine : Qt::DashLine));
        p.drawRoundedRect(cell, 4.0, 4.0);

        p.setFont(makeNodeFont(6.5f, QFont::Bold));
        p.setPen(UI::Theme::color(241, 245, 249));
        p.drawText(QRectF(cell.left() + 5, cell.bottom() - 15, cell.width() - 10, 12), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("%1 px").arg(size));
        if (!slot.image.isNull()) {  // copy this picture to the clipboard
            const QRectF copy = layout.copyRect(i);
            const bool copyHover = hovered == Canvas::IconConverterLayout::CopyBase + i;
            p.setPen(Qt::NoPen);
            p.setBrush(copyHover ? UI::Theme::color(29, 77, 101) : UI::Theme::color(18, 29, 43));
            p.drawRoundedRect(copy, 3, 3);
            crispIcon(p, copy.adjusted(2, 2, -2, -2), UI::IconType::Copy, copyHover ? "#ffffff" : UI::Theme::primary().name());
        }
        if (explicitImage) {
            const QRectF close = layout.closeRect(i);
            p.setPen(Qt::NoPen);
            p.setBrush(UI::Theme::color(18, 29, 43));
            p.drawRoundedRect(close, 3, 3);
            crispIcon(p, close.adjusted(3, 3, -3, -3), UI::IconType::WinClose, UI::Theme::primary().name());
        } else if (slot.image.isNull() == false) {
            p.setFont(makeNodeFont(6.0f));
            p.setPen(UI::Theme::color(148, 163, 184));
            p.drawText(QRectF(cell.left() + 5, cell.bottom() - 26, cell.width() - 10, 11), Qt::AlignLeft | Qt::AlignVCenter,
                       UI::I18n::text(custom ? "connected" : "auto"));
        }
    }

    // ---- divider ----
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.drawLine(QPointF(layout.dividerX, layout.leftHeader.top()), QPointF(layout.dividerX, layout.leftView.bottom()));

    // ---- Output ---- (what an export writes: includes the output smoothing)
    const auto output = State::outputSlots(node);
    headerStrip(p, layout.rightHeader, UI::I18n::text("Output"));
    p.setFont(makeNodeFont(7.0f));
    p.setPen(UI::Theme::color(148, 172, 196));
    p.drawText(layout.rightHeader.adjusted(0, 0, -8, 0), Qt::AlignVCenter | Qt::AlignRight,
               QString("%1 %2").arg(output.size()).arg(UI::I18n::text("sizes")));
    panel(p, layout.rightView);
    if (!hasImage) {
        p.setFont(makeNodeFont(8.0f));
        p.setPen(UI::Theme::color(100, 116, 139));
        p.drawText(layout.rightView.adjusted(12, 0, -12, 0), Qt::AlignCenter | Qt::TextWordWrap,
                   UI::I18n::text("Drop images on the sizes to build the icon"));
    } else {
        const float side = std::min(layout.rightView.width() - 16.0f, (layout.rightView.height() - 34.0f) * 0.56f);
        const QRectF big(layout.rightView.center().x() - side / 2, layout.rightView.top() + 8.0f, side, side);
        drawChecker(p, big, 8.0f);
        const int largest = output.isEmpty() ? 0 : output.lastKey();
        if (largest)
            drawIcon(p, output.value(largest).image, big.adjusted(4, 4, -4, -4));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.drawRoundedRect(big, 4.0, 4.0);

        // 1:1 strip: how the smaller sizes really look in Explorer and the taskbar.
        const int strip[] = {64, 48, 32, 24, 16};
        float total = 0;
        for (int s : strip) total += s + 12.0f;
        float x = layout.rightView.center().x() - (total - 12.0f) / 2;
        const float baseline = big.bottom() + 12.0f + 64.0f;
        for (int s : strip) {
            const QRectF box(x, baseline - s, s, s);
            if (output.contains(s)) {
                drawChecker(p, box, 4.0f);
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform, false);
                p.drawImage(box, output.value(s).image);
                p.restore();
            }
            p.setFont(makeNodeFont(6.0f));
            p.setPen(UI::Theme::color(100, 116, 139));
            p.drawText(QRectF(x - 6, baseline + 2, s + 12.0f, 11), Qt::AlignCenter, QString::number(s));
            x += s + 12.0f;
        }
        const QString last = State::lastPath(node);
        p.setFont(makeNodeFont(7.0f));
        p.setPen(UI::Theme::color(148, 172, 196));
        p.drawText(QRectF(layout.rightView.left() + 8, baseline + 16.0f, layout.rightView.width() - 16, 14), Qt::AlignCenter,
                   p.fontMetrics().elidedText(last.isEmpty() ? UI::I18n::text("Not saved yet") : QFileInfo(last).fileName(),
                                              Qt::ElideMiddle, int(layout.rightView.width()) - 16));
    }

    // ---- output smoothing: menu of sizes + strength slider ----
    {
        const QList<int> smoothed = State::smoothSizes(node);
        const bool active = !smoothed.isEmpty();
        const QString label = !active ? UI::I18n::text("Smooth: off")
                              : smoothed.size() == int(sizes.size()) ? UI::I18n::text("Smooth: all")
                                                                     : UI::I18n::text("Smooth:") + " " + QString::number(smoothed.size()) + " " + UI::I18n::text("sizes");
        const QRectF menu = layout.smoothMenu;
        p.setPen(Qt::NoPen);
        const QColor fill = active ? UI::Theme::violet() : UI::Theme::color(30, 41, 59);
        const bool menuHover = hovered == Canvas::IconConverterLayout::SmoothMenu;
        p.setBrush(menuHover ? fill.lighter(125) : fill);
        p.drawRoundedRect(menu, 5.0, 5.0);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        p.setPen(active ? QColor(Qt::white) : UI::Theme::color(203, 213, 225));
        p.drawText(menu.adjusted(8, 0, -20, 0), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(label, Qt::ElideRight, int(menu.width()) - 28));
        p.setPen(QPen(active ? QColor(Qt::white) : UI::Theme::color(148, 163, 184), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF c(menu.right() - 11, menu.center().y());
        p.drawPolyline(QPolygonF() << QPointF(c.x() - 3.5, c.y() - 1.5) << QPointF(c.x(), c.y() + 2.0) << QPointF(c.x() + 3.5, c.y() - 1.5));

        const int strength = State::smoothingStrength(node);
        const QRectF s = layout.smoothSlider;
        const QRectF track(s.left() + 6, s.center().y() - 2, s.width() - 12, 4);
        const double fraction = (strength - 1) / 99.0;
        const QColor accent = active ? UI::Theme::violet().lighter(135) : UI::Theme::color(71, 85, 105);
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(51, 65, 85));
        p.drawRoundedRect(track, 2, 2);
        p.setBrush(accent);
        p.drawRoundedRect(QRectF(track.left(), track.top(), track.width() * fraction, track.height()), 2, 2);
        const bool sliderHover = hovered == Canvas::IconConverterLayout::SmoothSlider;
        p.setBrush(sliderHover ? QColor(Qt::white) : accent.lighter(sliderHover ? 150 : 115));
        p.drawEllipse(QPointF(track.left() + track.width() * fraction, track.center().y()), sliderHover ? 6.5 : 5.5, sliderHover ? 6.5 : 5.5);
        p.setFont(makeNodeFont(7.0f));
        p.setPen(active ? UI::Theme::color(203, 213, 225) : UI::Theme::color(100, 116, 139));
        p.drawText(layout.smoothValue, Qt::AlignVCenter | Qt::AlignRight, QString::number(strength) + " %");
    }

    // ---- icon name (the .ico is saved under it) ----    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(167, 190, 218));
    p.drawText(QRectF(layout.nameRow.left() + 2, layout.nameRow.top(), 48, layout.nameRow.height()), Qt::AlignVCenter | Qt::AlignLeft, UI::I18n::text("Name"));
    if (context.textController)
        renderNodeTextField(p, node, "icon_name", context.textController);

    // ---- bottom bar ----
    QString status = hasImage ? QString::number(customCount) + " " + UI::I18n::text("custom") + " / " +
                                    QString::number(int(sizes.size()) - customCount) + " " + UI::I18n::text("auto-generated")
                              : UI::I18n::text("Add an image to build all sizes automatically.");
    if (const QString master = State::sourcePath(node); !master.isEmpty())
        status += "  -  " + UI::I18n::text("master") + ": " + QFileInfo(master).fileName();
    p.setFont(makeNodeFont(7.5f));
    p.setPen(UI::Theme::color(100, 116, 139));
    p.drawText(layout.status, Qt::AlignVCenter | Qt::AlignLeft,
               p.fontMetrics().elidedText(status, Qt::ElideMiddle, int(layout.status.width())));
    textButton(p, layout.loadIco, UI::I18n::text("Load ICO"), UI::Theme::color(30, 41, 59), UI::Theme::color(226, 232, 240), false, hovered == Canvas::IconConverterLayout::LoadIco);
    textButton(p, layout.reset, UI::I18n::text("Reset"), UI::Theme::color(30, 41, 59), UI::Theme::color(226, 232, 240), false, hovered == Canvas::IconConverterLayout::Reset);
    textButton(p, layout.savePng, UI::I18n::text("Export PNGs"), UI::Theme::color(30, 41, 59), UI::Theme::color(226, 232, 240), false, hovered == Canvas::IconConverterLayout::SavePng);
    textButton(p, layout.saveIco, UI::I18n::text("Save .ico"), hasImage ? UI::Theme::color(16, 185, 129) : UI::Theme::color(30, 41, 59),
               hasImage ? QColor(Qt::white) : UI::Theme::color(100, 116, 139), true, hovered == Canvas::IconConverterLayout::SaveIco);
}
}
