#pragma once
#include "NodeEntity.h"
#include "core/icon/IconEncoder.h"
#include <QRectF>
#include <algorithm>

namespace Canvas {
// Shared by the painter and the press handler so hit areas match what is drawn.
struct IconConverterLayout {
    explicit IconConverterLayout(const NodeEntity& node) {
        const float contentW = node.getBounds().width - 20.0f;
        const float top = node.getHeaderHeight() + 6.0f;
        source = QRectF(10, top, contentW, 24);
        const int count = int(Core::Icon::Sizes.size());
        const float gap = 6.0f;
        const float cellW = (contentW - gap * (count - 1)) / count;
        const float cellH = cellW + 22.0f;
        for (int i = 0; i < count; ++i)
            cells.push_back(QRectF(10 + i * (cellW + gap), source.bottom() + 8.0f, cellW, cellH));
        const float btnH = 28.0f;
        const float btnY = node.getBounds().height - 12.0f - btnH;
        edit = QRectF(10, btnY, (contentW - 8.0f) * 0.5f, btnH);
        save = QRectF(edit.right() + 8.0f, btnY, contentW - edit.width() - 8.0f, btnH);
        status = QRectF(10, cells.back().bottom() + 8.0f, contentW, std::max<qreal>(16.0, btnY - cells.back().bottom() - 14.0f));
    }
    int slotAt(float x, float y) const {
        for (int i = 0; i < int(cells.size()); ++i)
            if (cells[i].contains(x, y)) return i;
        return -1;
    }
    QRectF source, edit, save, status;
    std::vector<QRectF> cells;
};
}
