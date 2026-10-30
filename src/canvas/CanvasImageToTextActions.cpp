#include "services/ImageToText.h"
#include "CanvasWidgetSupport.h"

namespace UI {
void CanvasWidget::imageToTextForViewer(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getProperty("viewer_ocr_busy", "0") == "1")
        return;
    const QString path = QString::fromStdString(node->getImagePathA());
    if (path.isEmpty() || !QFile::exists(path)) {
        emit statusMessageChanged(tr("Image to text: load an image first"));
        return;
    }
    node->setProperty("viewer_ocr_busy", "1");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged(tr("Recognizing text..."));

    const Canvas::EntityId id = node->getId();
    QPointer<CanvasWidget> guard(this);
    Services::ImageToText::recognize(path, [guard, id](bool ok, const QString &result) {
        if (!guard)
            return;
        const auto viewer = std::dynamic_pointer_cast<Canvas::NodeEntity>(guard->m_scene.getEntity(id));
        if (!viewer)
            return;
        viewer->setProperty("viewer_ocr_busy", "0");
        if (ok) {
            viewer->setProperty("viewer_ocr_text", result.toStdString());
            viewer->setProperty("viewer_prompt_collapsed", "0");  // open the field so the text is visible
            emit guard->statusMessageChanged(tr("Text recognized"));
        } else
            emit guard->statusMessageChanged(tr("Image to text failed: ") + result);
        viewer->markDirty();
        guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
        guard->update();
    });
}
}
