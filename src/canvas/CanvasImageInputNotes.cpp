#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"

namespace UI {

void CanvasWidget::sendImageInputSingleCropToNote(const std::shared_ptr<Canvas::NodeEntity> &node) {
    sendImageInputToNote(node, 1);
}

void CanvasWidget::sendImageInputFramesToNote(const std::shared_ptr<Canvas::NodeEntity> &node) {
    sendImageInputToNote(node, 2);
}

void CanvasWidget::sendImageInputToNote(const std::shared_ptr<Canvas::NodeEntity> &node, int mode) {
    if (!node)
        return;
    auto config = *node;
    config.setImageInputMode(mode);
    const auto result = Services::ImageInputService::prepare(
        config, QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/input-assets");
    if (!result.error.isEmpty()) {
        emit statusMessageChanged(result.error);
        return;
    }
    auto note = Canvas::NodeFactory::createNoteNode(
        m_scene.generateId(), node->getBounds().x + node->getBounds().width + 40, node->getBounds().y);
    Core::Text::NoteNodeState state;
    state.text = "Images from " + node->getTitle();
    state.activeTab = "reference";
    for (const auto &frame : result.frames) {
        Core::Text::NoteReferenceItem item;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        item.image = frame.path.toStdString();
        item.caption = QString("Frame #%1").arg(frame.frame).toStdString();
        state.references.push_back(item);
    }
    state.saveToNode(*note);
    m_scene.addEntity(note);
    m_scene.select(note->getId());
    update();
    emit statusMessageChanged(
        QString("Sent %1 original-resolution images to Note").arg(result.frames.size()));
}

} // namespace UI
