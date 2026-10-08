#pragma once

#include <QPainter>
#include <QPixmap>
#include <memory>
#include "../document/Document.h"

namespace QuickCanvas {

class CanvasRenderer {
public:
    CanvasRenderer();

    void drawCheckerboard(QPainter& painter, const QRectF& rect, double zoom) const;
    void drawDocument(QPainter& painter, const Document* doc, double zoom, int marchingAntsPhase = 0) const;
    void drawMarchingAnts(QPainter& painter, const SelectionMask& mask, double zoom, int phase) const;

private:
    void initCheckerboardPixmap();
    QPixmap m_checkerboardPixmap;
};

} // namespace QuickCanvas
