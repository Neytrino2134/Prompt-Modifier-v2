#include "CanvasWidgetSupport.h"
namespace UI {
void CanvasWidget::sendImageInputSingleCropToNote(const std::shared_ptr<Canvas::NodeEntity> &node) {
    sendImageInputToNote(node, 1);
}
void CanvasWidget::sendImageInputFramesToNote(const std::shared_ptr<Canvas::NodeEntity> &node) {
    sendImageInputToNote(node, 2);
}
void CanvasWidget::sendImageInputToNote(const std::shared_ptr<Canvas::NodeEntity> &node, int mode) {
    prepareImageInputAssets(node, 2, mode);
}
} // namespace UI
