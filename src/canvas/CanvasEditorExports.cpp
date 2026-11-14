#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::exportEditorImages(std::shared_ptr<Canvas::NodeEntity> node, bool all) {
    const auto frames = Services::exportFrames(*node, all);
    if (frames.isEmpty()) {
        emit statusMessageChanged("No generated frames selected");
        return;
    }
    const bool zip = node->getProperty("editor_create_zip", "0") == "1";
    const auto destination =
        zip ? Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip, "frames.zip")
            : Services::StoragePaths::directory(Services::StoragePaths::Category::Images);
    if (destination.isEmpty())
        return;
    const auto result = zip ? Services::exportFramesZip(frames, destination)
                            : Services::exportFramesFolder(frames, destination);
    emit statusMessageChanged(result.error.isEmpty()
                                  ? QString("Exported %1 frames to %2").arg(result.count).arg(destination)
                                  : QString("Exported %1 frames. %2").arg(result.count).arg(result.error));
}

void CanvasWidget::exportEditorImagesZip(std::shared_ptr<Canvas::NodeEntity> node, bool all) {
    if (!node)
        return;
    const auto frames = Services::exportFrames(*node, all);
    if (frames.isEmpty()) {
        emit statusMessageChanged("No generated frames selected for ZIP export");
        return;
    }
    QString defaultName = QString("frames_%1.zip").arg(node->getId());
    QString destination =
        Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip, defaultName);
    if (destination.isEmpty())
        return;
    const auto result = Services::exportFramesZip(frames, destination);
    emit statusMessageChanged(
        result.error.isEmpty() ? QString("Exported %1 frames to ZIP: %2").arg(result.count).arg(destination)
                               : QString("Exported %1 frames. %2").arg(result.count).arg(result.error));
}

void CanvasWidget::sendEditorInputsToNote(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    auto imgs = node->getEditorInputImages();
    if (imgs.empty() && !node->getImagePathA().empty())
        imgs.push_back(node->getImagePathA());
    if (imgs.empty()) {
        emit statusMessageChanged("No input images to send to Note");
        return;
    }

    Canvas::EntityId noteId = m_scene.generateId();
    float nx = node->getBounds().x + node->getBounds().width + 40.0f;
    float ny = node->getBounds().y;
    auto noteNode = Canvas::NodeFactory::createNoteNode(noteId, nx, ny);

    Core::Text::NoteNodeState noteState;
    noteState.text =
        QString("References from %1 (Inputs)").arg(QString::fromStdString(node->getTitle())).toStdString();
    noteState.activeTab = "reference";

    int idx = 1;
    for (const auto &img : imgs) {
        if (img.empty() || !QFile::exists(QString::fromStdString(img)))
            continue;
        Core::Text::NoteReferenceItem item;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        item.image = img;
        item.caption = QString("Input Image #%1").arg(idx++).toStdString();
        noteState.references.push_back(item);
    }

    noteState.saveToNode(*noteNode);
    m_scene.clearSelection();
    noteNode->setSelected(true);
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(
        &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{noteNode}));

    m_imageRenderer->getNodeUiRenderer().invalidateNode(noteId);
    update();
    emit statusMessageChanged(
        QString("Created Note node with %1 input references").arg(noteState.references.size()));
}

void CanvasWidget::sendEditorOutputsToNote(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    const auto &imgs = node->getEditorOutputImages();
    std::vector<std::string> validImgs;
    for (const auto &img : imgs) {
        if (!img.empty() && QFile::exists(QString::fromStdString(img))) {
            validImgs.push_back(img);
        }
    }
    if (validImgs.empty() && !node->getOutputImagePath().empty() &&
        QFile::exists(QString::fromStdString(node->getOutputImagePath()))) {
        validImgs.push_back(node->getOutputImagePath());
    }
    if (validImgs.empty()) {
        emit statusMessageChanged("No output images to send to Note");
        return;
    }

    Canvas::EntityId noteId = m_scene.generateId();
    float nx = node->getBounds().x + node->getBounds().width + 40.0f;
    float ny = node->getBounds().y;
    auto noteNode = Canvas::NodeFactory::createNoteNode(noteId, nx, ny);

    Core::Text::NoteNodeState noteState;
    noteState.text = QString("References from %1 (Generated Outputs)")
                         .arg(QString::fromStdString(node->getTitle()))
                         .toStdString();
    noteState.activeTab = "reference";

    int idx = 1;
    for (const auto &img : validImgs) {
        Core::Text::NoteReferenceItem item;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        item.image = img;
        item.caption = QString("Frame #%1").arg(idx++).toStdString();
        noteState.references.push_back(item);
    }

    noteState.saveToNode(*noteNode);
    m_scene.clearSelection();
    noteNode->setSelected(true);
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(
        &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{noteNode}));

    m_imageRenderer->getNodeUiRenderer().invalidateNode(noteId);
    update();
    emit statusMessageChanged(
        QString("Created Note node with %1 output frame references").arg(noteState.references.size()));
}

} // namespace UI
