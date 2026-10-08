#include "FillBucketTool.h"
#include "ToolManager.h"
#include "../document/Document.h"
#include "../layers/BitmapLayer.h"
#include "../selection/MagicWand.h"
#include "../commands/CanvasCommands.h"
#include <queue>
#include <vector>

namespace QuickCanvas {

FillBucketTool::FillBucketTool(ToolManager* toolManager) : m_toolManager(toolManager) {}

void FillBucketTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;

    auto activeLayer = doc->getLayerStack().getActiveLayer();
    if (!activeLayer || activeLayer->getType() != LayerType::Bitmap || activeLayer->isPixelsLocked()) {
        return;
    }

    auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
    if (!bmp) return;

    QImage& img = bmp->getImage();
    QPoint pt = (docPos - bmp->getPosition()).toPoint();
    if (!img.rect().contains(pt)) return;

    QImage initialImage = img.copy();
    QRgb targetColor = img.pixel(pt);
    QColor fillColor = m_toolManager ? m_toolManager->getForegroundColor() : Qt::white;
    QRgb fillRgb = fillColor.rgba();

    if (targetColor == fillRgb) return;

    int width = img.width();
    int height = img.height();
    int tol = m_toolManager ? m_toolManager->getTolerance() : 32;
    double threshold = (tol / 255.0) * 75.0;

    std::vector<bool> visited(width * height, false);
    std::queue<QPoint> queue;

    queue.push(pt);
    visited[pt.y() * width + pt.x()] = true;
    img.setPixel(pt, fillRgb);

    const int dx[] = { 0, 0, 1, -1 };
    const int dy[] = { 1, -1, 0, 0 };

    while (!queue.empty()) {
        QPoint p = queue.front();
        queue.pop();

        for (int i = 0; i < 4; ++i) {
            int nx = p.x() + dx[i];
            int ny = p.y() + dy[i];

            if (nx >= 0 && nx < width && ny >= 0 && ny < height) {
                int idx = ny * width + nx;
                if (!visited[idx]) {
                    visited[idx] = true;
                    QRgb cur = initialImage.pixel(nx, ny);
                    if (MagicWand::colorDistance(cur, targetColor) <= threshold) {
                        img.setPixel(nx, ny, fillRgb);
                        queue.push(QPoint(nx, ny));
                    }
                }
            }
        }
    }

    doc->getUndoStack().push(new BitmapEditCommand(bmp, initialImage, img, "Заливка цветом"));
    doc->setModified(true);
    emit doc->contentChanged();
}

} // namespace QuickCanvas
