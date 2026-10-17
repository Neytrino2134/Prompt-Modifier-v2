#pragma once
#include "NodeEntity.h"
#include "core/text/DataReaderNodeState.h"
#include <algorithm>

namespace Canvas {
struct DataReaderLayout {
    enum { Auto = 0, Text = 1, Images = 2, Media = 3, Refresh = 4, Copy = 5, Previous = 6, Next = 7, Thumbnail = 100 };
    float width, height, top;
    int view, selected, count, thumbnailCount;
    bool showImages, showText,showMedia;
    explicit DataReaderLayout(const NodeEntity &node) {
        const auto state = Core::Text::DataReaderNodeState::fromNode(node);
        width = node.getBounds().width;
        height = node.getBounds().height;
        top = node.getHeaderHeight() + 8;
        view = std::clamp(QString::fromStdString(node.getProperty("reader_view", "0")).toInt(), 0, 3);
        count = int(state.images.size());
        selected = count ? std::clamp(state.selectedImageIndex, 0, count - 1) : 0;
        thumbnailCount = std::clamp(int((width - 88) / 48), 1, 12);
        showMedia=view==Media||(view==Auto&&!state.mediaFiles.empty()&&state.images.empty());
        showImages=view==Images||(view==Auto&&count>0);
        showText = !showMedia && (view == Text || (view == Auto && (!state.text.empty() || count == 0)));
    }
    QRectF tab(int i) const { return {12 + i * (width - 24) / 4, top, (width - 24) / 4 - 4, 28}; }
    QRectF footer(int i) const { return {12 + i * (width - 20) / 2, height - 42, (width - 28) / 2, 30}; }
    QRectF body() const { return {12, top + 54, width - 24, std::max(36.f, height - 50 - (top + 54))}; }
    QRectF media() const {
        auto r = body();
        if (showText)
            r.setHeight(std::max(90., r.height() * .58));
        return r;
    }
    QRectF preview() const { return media().adjusted(8, 8, -8, -50); }
    QRectF text() const {
        auto r = body();
        if (showImages)
            r.setTop(media().bottom() + 8);
        return r;
    }
    QRectF arrow(bool next) const {
        const auto r = media();
        return {next ? r.right() - 26 : r.left() + 4, r.bottom() - 38, 22, 30};
    }
    int first() const { return selected / thumbnailCount * thumbnailCount; }
    QRectF thumb(int i) const {
        const auto r = media();
        return {r.left() + 30 + i * 48, r.bottom() - 40, 42, 34};
    }
    int hit(QPointF p) const {
        for (int i = 0; i < 4; ++i)
            if (tab(i).contains(p))
                return i;
        for (int i = 0; i < 2; ++i)
            if (footer(i).contains(p))
                return Refresh + i;
        if (showImages) {
            if (count > 0 && arrow(false).contains(p) && selected > 0)
                return Previous;
            if (count > 0 && arrow(true).contains(p) && selected + 1 < count)
                return Next;
            for (int i = 0; i < thumbnailCount && first() + i < count; ++i)
                if (thumb(i).contains(p))
                    return Thumbnail + first() + i;
        }
        return -1;
    }
    Qt::CursorShape cursor(QPointF p) const {
        if (hit(p) >= 0)
            return Qt::PointingHandCursor;
        return showText && text().contains(p) ? Qt::IBeamCursor : Qt::ArrowCursor;
    }
};
} // namespace Canvas
