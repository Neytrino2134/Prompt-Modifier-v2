#include "../../src/pixflow/selection/SelectionMask.h"
#include "../../src/pixflow/selection/MagicWand.h"
#include <QPainter>
#include <cassert>
#include <iostream>

int runSelectionTests() {
    std::cout << "[TEST] SelectionMask & MagicWand..." << std::endl;

    // 1. Selection Mask Boolean operations
    QuickCanvas::SelectionMask mask(100, 100);
    if (!mask.isEmpty()) return 1;

    mask.selectRect(QRect(10, 10, 20, 20), QuickCanvas::SelectionMode::New);
    if (mask.isEmpty() || mask.getAlpha(15, 15) != 255 || mask.getAlpha(5, 5) != 0) return 1;
    if (!mask.contains(QPointF(15, 15)) || mask.contains(QPointF(5, 5))) return 1;

    // Translation
    mask.translate(10, 5);
    if (!mask.contains(QPointF(25, 20)) || mask.contains(QPointF(15, 15))) return 1;

    // Add another rectangle
    mask.selectRect(QRect(50, 50, 20, 20), QuickCanvas::SelectionMode::Add);
    if (mask.getAlpha(25, 20) != 255 || mask.getAlpha(55, 55) != 255) return 1;

    // Invert & clear
    mask.clear();
    if (!mask.isEmpty()) return 1;

    // 2. Magic Wand Flood Fill
    QImage testImg(100, 100, QImage::Format_ARGB32_Premultiplied);
    testImg.fill(Qt::white);
    QPainter p(&testImg);
    p.fillRect(QRect(20, 20, 30, 30), Qt::red);
    p.end();

    QuickCanvas::MagicWandOptions opts;
    opts.tolerance = 10;
    opts.contiguous = true;
    opts.antialiasing = false;

    QImage wandMask = QuickCanvas::MagicWand::createSelection(testImg, QPoint(25, 25), opts);
    if (wandMask.isNull() || qGray(wandMask.pixel(25, 25)) != 255 || qGray(wandMask.pixel(5, 5)) != 0) {
        return 1;
    }

    std::cout << "  -> Selection tests passed." << std::endl;
    return 0;
}
