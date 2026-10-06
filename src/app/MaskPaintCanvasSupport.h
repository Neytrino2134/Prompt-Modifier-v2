#pragma once
#include "MaskPaintCanvas.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QFocusEvent>
#include <cmath>

namespace UI {

inline QBrush createCheckerboardBrush() {
    QPixmap pm(20, 20);
    QPainter p(&pm);
    p.fillRect(0, 0, 10, 10, QColor("#cccccc"));
    p.fillRect(10, 10, 10, 10, QColor("#cccccc"));
    p.fillRect(10, 0, 10, 10, QColor("#ffffff"));
    p.fillRect(0, 10, 10, 10, QColor("#ffffff"));
    return QBrush(pm);
}

inline double snapValue(double val, double target, double threshold) {
    return std::abs(val - target) < threshold ? target : val;
}



















































// Canvas resolution, aspect ratio and background


















































} // namespace UI
