#pragma once
#include "NodeEntity.h"
#include "core/icon/IconEncoder.h"
#include <QRectF>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace Canvas {
// Shared by the painter and the press/drop handlers so hit areas match what is drawn.
// Left: "Input Images" table (256 -> 16, left to right, wrapping like Image Input).
// Right: "Output" preview. Bottom: status and save buttons.
struct IconConverterLayout {
    static constexpr float MinWidth = 640.0f, MinHeight = 540.0f;

    static int requestedThumb(const NodeEntity& node) {
        return std::clamp(QString::fromStdString(node.getProperty("icon_thumb", "96")).toInt(), 48, 192);
    }
    static int steppedThumb(int current, int direction) { return std::clamp(current + direction * 16, 48, 192); }
    // Icon sizes in display order: largest first.
    static std::vector<int> displaySizes() {
        std::vector<int> sizes(Core::Icon::Sizes.begin(), Core::Icon::Sizes.end());
        std::sort(sizes.begin(), sizes.end(), std::greater<int>());
        return sizes;
    }

    explicit IconConverterLayout(const NodeEntity& node) {
        const float width = node.getBounds().width, height = node.getBounds().height;
        const float gap = 10.0f;
        const float top = node.getHeaderHeight() + 6.0f;
        bar = QRectF(10, height - 10.0f - 36.0f, width - 20.0f, 36.0f);
        // Name row above the bar: label + editable field (the .ico is saved under this name).
        nameRow = QRectF(10, bar.top() - 8.0f - 28.0f, width - 20.0f, 28.0f);
        nameField = QRectF(nameRow.left() + 52.0f, nameRow.top(), nameRow.width() - 52.0f, nameRow.height());
        const float panelsBottom = nameRow.top() - 8.0f;
        const float usable = width - 20.0f - gap;
        const float leftW = std::floor(usable * 0.56f);
        const float rightW = usable - leftW;
        leftHeader = QRectF(10, top, leftW, 26);
        rightHeader = QRectF(10 + leftW + gap, top, rightW, 26);
        leftView = QRectF(leftHeader.left(), leftHeader.bottom() + 6.0f, leftW, panelsBottom - leftHeader.bottom() - 6.0f);
        rightView = QRectF(rightHeader.left(), rightHeader.bottom() + 6.0f, rightW, leftView.height());
        dividerX = 10 + leftW + gap / 2.0f;
        // Bottom of the Output panel: which sizes are smoothed (menu) and how strongly (slider).
        smoothMenu = QRectF(rightView.left() + 8, rightView.bottom() - 32, 138, 24);
        smoothSlider = QRectF(smoothMenu.right() + 12, rightView.bottom() - 32, std::max(40.0f, float(rightView.right() - 8 - 40 - smoothMenu.right() - 12)), 24);
        smoothValue = QRectF(smoothSlider.right() + 4, rightView.bottom() - 32, 36, 24);

        plusButton = QRectF(leftHeader.right() - 24, leftHeader.top() + 3, 20, 20);
        minusButton = QRectF(plusButton.left() - 24, leftHeader.top() + 3, 20, 20);
        convertButton = QRectF(minusButton.left() - 8 - 118, leftHeader.top() + 3, 118, 20);

        // Largest thumbnail <= the requested size that still fits every cell in the viewport.
        const int count = int(Core::Icon::Sizes.size());
        const float cellGap = 6.0f;
        int thumb = requestedThumb(node);
        for (; thumb > 32; thumb -= 4) {
            const int fitCols = std::max(1, int(std::floor((leftView.width() - 8.0f + cellGap) / (thumb + cellGap))));
            const int fitRows = (count + fitCols - 1) / fitCols;
            if (fitRows * (thumb + cellGap) - cellGap <= leftView.height() - 8.0f) break;
        }
        columns = std::max(1, int(std::floor((leftView.width() - 8.0f + cellGap) / (thumb + cellGap))));
        cellSize = float(thumb);
        for (int i = 0; i < count; ++i)
            cells.push_back(QRectF(leftView.left() + 4.0f + (i % columns) * (thumb + cellGap),
                                   leftView.top() + 4.0f + (i / columns) * (thumb + cellGap), thumb, thumb));

        saveIco = QRectF(bar.right() - 112, bar.top() + 4, 112, 28);
        savePng = QRectF(saveIco.left() - 8 - 112, bar.top() + 4, 112, 28);
        reset = QRectF(savePng.left() - 8 - 84, bar.top() + 4, 84, 28);
        loadIco = QRectF(reset.left() - 8 - 92, bar.top() + 4, 92, 28);
        status = QRectF(bar.left() + 4, bar.top(), loadIco.left() - bar.left() - 12, bar.height());
    }
    int cellAt(float x, float y) const {
        for (int i = 0; i < int(cells.size()); ++i)
            if (cells[i].contains(x, y)) return i;
        return -1;
    }
    // Hover ids: 100 + cell index, otherwise one id per button; -1 over free space.
    enum Control { Plus = 1, Minus, Convert, Reset, SavePng, SaveIco, LoadIco, SmoothMenu, SmoothSlider };
    int hoverAt(float x, float y) const {
        for (int i = 0; i < int(cells.size()); ++i)
            if (copyRect(i).contains(x, y)) return CopyBase + i;
        if (const int cell = cellAt(x, y); cell >= 0) return 100 + cell;
        const std::pair<const QRectF*, int> buttons[] = {{&plusButton, Plus}, {&minusButton, Minus}, {&convertButton, Convert},
                                                         {&reset, Reset}, {&savePng, SavePng}, {&saveIco, SaveIco}, {&loadIco, LoadIco},
                                                         {&smoothMenu, SmoothMenu}, {&smoothSlider, SmoothSlider}};
        for (const auto& [rect, id] : buttons)
            if (rect->contains(x, y)) return id;
        return -1;
    }
    QRectF closeRect(int index) const {
        const QRectF& c = cells[index];
        return QRectF(c.right() - 18, c.top() + 2, 16, 16);
    }
    // Copy button in the top-left corner of a frame (the close button sits in the top-right corner).
    static constexpr int CopyBase = 200;
    QRectF copyRect(int index) const {
        const QRectF& c = cells[index];
        return QRectF(c.left() + 2, c.top() + 2, 16, 16);
    }
    QRectF bar, nameRow, nameField, leftHeader, rightHeader, leftView, rightView;
    QRectF smoothMenu, smoothSlider, smoothValue;
    QRectF plusButton, minusButton, convertButton, saveIco, savePng, reset, loadIco, status;
    float dividerX = 0, cellSize = 96;
    int columns = 1;
    std::vector<QRectF> cells;  // displaySizes() order
};
}
