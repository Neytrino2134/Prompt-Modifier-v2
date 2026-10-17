#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "canvas/DataReaderLayout.h"
#include "services/PreviewImageCache.h"
#include <QImageReader>

namespace Rendering::Nodes {
void paintDataReader(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto state = Core::Text::DataReaderNodeState::fromNode(node);
    const Canvas::DataReaderLayout l(node);
    auto button = [&](QRectF r, const QString &text, int id, bool active = false, bool enabled = true) {
        p.setPen(Qt::NoPen);
        p.setBrush(!enabled                               ? UI::Theme::color(20, 29, 40)
                   : active                               ? UI::Theme::color(0, 131, 164)
                   : node.getHoveredEditorControl() == id ? UI::Theme::color(37, 74, 91)
                                                          : UI::Theme::color(25, 39, 54));
        p.drawRoundedRect(r, 6, 6);
        p.setPen(enabled ? UI::Theme::color(223, 236, 244) : UI::Theme::color(91, 110, 125));
        p.setFont(makeNodeFont(8, QFont::DemiBold));
        p.drawText(r, Qt::AlignCenter, UI::I18n::text(text));
    };
    for (int i = 0; i < 4; ++i)
        button(l.tab(i), QStringList{"All data", "Text", "Images", "Media"}[i], i, l.view == i);
    p.setFont(makeNodeFont(7, QFont::Normal));
    p.setPen(UI::Theme::color(123, 164, 184));
    p.drawText(
        QRectF(14, l.top + 32, l.width - 28, 18), Qt::AlignVCenter, UI::I18n::text(QString("%1 characters  ·  %2 images").arg(QString::fromStdString(state.text).size()).arg(l.count)));
    auto image = [&](const std::string &path, const QRectF &rect) {
        QImageReader reader(QString::fromStdString(path));
        const auto size = reader.size();
        if (!size.isValid())
            return false;
        const auto fitted = size.scaled(rect.size().toSize(), Qt::KeepAspectRatio);
        const QRectF target(rect.center() - QPointF(fitted.width() / 2., fitted.height() / 2.),
                            QSizeF(fitted));
        if (context.imagePreviewSink &&
            (*context.imagePreviewSink)({}, QString::fromStdString(path), target, UI::Theme::color(10, 18, 28))) {
            p.save();
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.fillRect(target, Qt::transparent);
            p.restore();
        } else {
            const auto preview = Services::PreviewImageCache::instance().get(
                QString::fromStdString(path), std::max(128, int(std::max(rect.width(), rect.height()))));
            p.drawImage(target, preview);
        }
        return true;
    };
    if(l.showMedia){paintMediaViewer(context);return;}
    if (l.showImages) {
        p.setPen(QPen(UI::Theme::color(43, 64, 81), 1));
        p.setBrush(UI::Theme::color(10, 18, 28));
        p.drawRoundedRect(l.media(), 8, 8);
        if (l.count > 0) {
            if (!image(state.images[l.selected], l.preview())) {
                p.setPen(UI::Theme::color(146, 166, 184));
                p.drawText(l.preview(), Qt::AlignCenter, UI::I18n::text("Image unavailable"));
            }
            button(l.arrow(false), "‹", l.Previous, false, l.selected > 0);
            button(l.arrow(true), "›", l.Next, false, l.selected + 1 < l.count);
            for (int i = 0; i < l.thumbnailCount && l.first() + i < l.count; ++i) {
                const int index = l.first() + i;
                const auto r = l.thumb(i);
                button(r, "", l.Thumbnail + index, index == l.selected);
                image(state.images[index], r.adjusted(3, 3, -3, -3));
            }
            p.setFont(makeNodeFont(6.5, QFont::DemiBold));
            p.setPen(UI::Theme::color(122, 226, 237));
            p.drawText(l.preview().adjusted(4, 4, -4, -4), Qt::AlignTop | Qt::AlignLeft, UI::I18n::text(QString("%1 / %2").arg(l.selected + 1).arg(l.count)));
        } else {
            p.setPen(UI::Theme::color(123, 149, 170));
            p.setFont(makeNodeFont(8));
            p.drawText(l.media(), Qt::AlignCenter, UI::I18n::text("Connect an image or image collection"));
        }
    }
    if (l.showText)
        renderNodeTextField(p, node, "content", context.textController);
    button(l.footer(0), "Refresh input", l.Refresh);
    button(l.footer(1), "Copy data", l.Copy);
}
} // namespace Rendering::Nodes
