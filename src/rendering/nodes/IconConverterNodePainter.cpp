#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "canvas/IconConverterLayout.h"
#include "core/icon/IconConverterState.h"
#include "services/PreviewImageCache.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include <QFileInfo>
#include <QPainterPath>

namespace Rendering::Nodes {
namespace {
void drawChecker(QPainter& p, const QRectF& box) {
    p.save();
    QPainterPath clip;
    clip.addRoundedRect(box, 4.0, 4.0);
    p.setClipPath(clip);
    p.fillRect(box, UI::Theme::color(20, 29, 45));
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(31, 43, 62));
    const float cell = 6.0f;
    for (float y = box.top(); y < box.bottom(); y += cell)
        for (float x = box.left(); x < box.right(); x += cell)
            if ((int((x - box.left()) / cell) + int((y - box.top()) / cell)) % 2 == 0)
                p.drawRect(QRectF(x, y, cell, cell));
    p.restore();
}
}

void paintIconConverter(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const Canvas::IconConverterLayout layout(node);
    using State = Core::Icon::IconConverterState;
    const auto& sizes = Core::Icon::Sizes;

    // Source line
    const QString source = State::sourcePath(node);
    const QStringList connected = State::connected(node);
    QString sourceText = UI::I18n::text("Source: none - drop an image or connect Image Input");
    if (!source.isEmpty())
        sourceText = UI::I18n::text("Source: ") + QFileInfo(source).fileName();
    else if (!connected.isEmpty())
        sourceText = UI::I18n::text("Source: ") + QString::number(connected.size()) + " " + UI::I18n::text("connected image(s)");
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(layout.source, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(56, 189, 248));
    p.drawText(layout.source.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft,
               p.fontMetrics().elidedText(sourceText, Qt::ElideMiddle, int(layout.source.width()) - 16));

    // One cell per icon size: explicit images get an accent border, generated ones are dimmed.
    QString fallbackPath = source;
    if (fallbackPath.isEmpty() && !connected.isEmpty())
        fallbackPath = connected.first();
    int customCount = 0;
    for (int i = 0; i < sizes.size(); ++i) {
        const int size = sizes[i];
        const QRectF cell = layout.cells[i];
        const QString slotPath = State::slotPath(node, size);
        const bool custom = !slotPath.isEmpty() && QFileInfo::exists(slotPath);
        customCount += custom ? 1 : 0;
        const QString shown = custom ? slotPath : fallbackPath;
        const QRectF box(cell.left(), cell.top(), cell.width(), cell.width());
        drawChecker(p, box);
        if (!shown.isEmpty() && QFileInfo::exists(shown)) {
            const QImage preview = Services::PreviewImageCache::instance().getOriginal(shown);
            if (!preview.isNull()) {
                p.save();
                p.setOpacity(custom ? 1.0 : 0.45);
                p.setRenderHint(QPainter::SmoothPixmapTransform, true);
                const QSizeF fit = QSizeF(preview.size()).scaled(box.size() - QSizeF(6, 6), Qt::KeepAspectRatio);
                p.drawImage(QRectF(box.center().x() - fit.width() / 2, box.center().y() - fit.height() / 2, fit.width(), fit.height()), preview);
                p.restore();
            }
        } else {
            p.setFont(makeNodeFont(11.0f, QFont::Bold));
            p.setPen(UI::Theme::color(71, 85, 105));
            p.drawText(box, Qt::AlignCenter, "+");
        }
        p.setPen(QPen(custom ? UI::Theme::color(16, 185, 129) : UI::Theme::color(51, 65, 85), custom ? 1.6 : 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(custom ? UI::Theme::color(226, 232, 240) : UI::Theme::color(148, 163, 184));
        p.drawText(QRectF(cell.left(), box.bottom() + 2.0, cell.width(), 16.0), Qt::AlignCenter, QString::number(size));
    }

    // Status line
    QString status;
    if (!State::hasAnyImage(node))
        status = UI::I18n::text("Add an image to build all sizes automatically.");
    else
        status = QString::number(customCount) + " " + UI::I18n::text("custom") + " / " +
                 QString::number(sizes.size() - customCount) + " " + UI::I18n::text("auto-generated");
    if (const QString last = State::lastPath(node); !last.isEmpty())
        status += "  -  " + QFileInfo(last).fileName();
    p.setFont(makeNodeFont(7.5f));
    p.setPen(UI::Theme::color(100, 116, 139));
    p.drawText(layout.status, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, status);

    // Buttons
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(layout.edit, 5.0, 5.0);
    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(layout.edit, Qt::AlignCenter, UI::I18n::text("Edit Sizes"));

    const bool ready = State::hasAnyImage(node);
    p.setPen(Qt::NoPen);
    p.setBrush(ready ? UI::Theme::color(16, 185, 129) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(layout.save, 5.0, 5.0);
    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(ready ? QColor(Qt::white) : UI::Theme::color(100, 116, 139));
    p.drawText(layout.save, Qt::AlignCenter, UI::I18n::text("Save .ico"));
}
}
