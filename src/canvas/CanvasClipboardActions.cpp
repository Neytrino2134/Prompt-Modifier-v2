#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::copySelectionToClipboard() {
    auto selected = m_scene.getSelectedEntities();
    if (selected.empty())
        return;

    QByteArray serializedData = Serialization::SceneSerializer::serializeSelected(m_scene);
    if (!serializedData.isEmpty()) {
        QApplication::clipboard()->setText(QString::fromUtf8(serializedData));
        emit statusMessageChanged(QString("Copied %1 entities to clipboard").arg(selected.size()));
    }
}

void CanvasWidget::duplicateSelected() {
    auto selected = m_scene.getSelectedEntities();
    if (selected.empty())
        return;

    QByteArray serializedData = Serialization::SceneSerializer::serializeSelected(m_scene);
    if (serializedData.isEmpty())
        return;

    auto created = Serialization::SceneSerializer::pasteFromByteArray(serializedData, m_scene, 50.0f, 50.0f);
    if (!created.empty()) {
        m_commandHistory.executeCommand(
            std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(created)));
        emit statusMessageChanged(QString("Duplicated %1 entities").arg(selected.size()));
    }
}

void CanvasWidget::pasteFromClipboard(const std::optional<Canvas::Point2D> &targetPos) {
    // 1. Check if clipboard has serialized node graph JSON
    QString text = QApplication::clipboard()->text().trimmed();
    if (text.startsWith("{") && text.contains("\"entities\"")) {
        auto created =
            Serialization::SceneSerializer::pasteFromByteArray(text.toUtf8(), m_scene, 40.0f, 40.0f);
        if (!created.empty()) {
            m_commandHistory.executeCommand(
                std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(created)));
            emit statusMessageChanged("Pasted nodes from clipboard");
            return;
        }
    }

    // 2. Extract image data or image file paths from clipboard
    auto items = m_clipboardService.extractClipboardItems();

    // 3. Determine world position where paste should occur
    Canvas::Point2D dropPos;
    if (targetPos.has_value()) {
        dropPos = *targetPos;
    } else {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        QPoint localMouse = mapFromGlobal(QCursor::pos());
        QPoint targetScreenPos;
        if (rect().contains(localMouse)) {
            targetScreenPos = localMouse;
        } else if (rect().contains(m_lastMousePos)) {
            targetScreenPos = m_lastMousePos;
        } else {
            targetScreenPos = QPoint(width() / 2, height() / 2);
        }
        dropPos = m_camera.screenToWorld(static_cast<float>(targetScreenPos.x()),
                                         static_cast<float>(targetScreenPos.y()), w, h);
    }

    // 4. Check if a single node is currently selected
    auto selected = m_scene.getSelectedEntities();
    std::shared_ptr<Canvas::NodeEntity> selNode = nullptr;
    if (selected.size() == 1) {
        selNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(selected[0]);
    }

    if (selNode && selNode->getKind()==Canvas::NodeKind::ImageInput && !items.empty()) {
        pasteImageInputFiles(selNode);return;
    }
    // If an image-compatible node is selected and we have an image in clipboard:
    if (selNode && !items.empty()) {
        std::string finalPath;
        if (items[0].type == Services::ClipboardItem::Type::FilePath) {
            finalPath = items[0].filePath;
        } else if (items[0].type == Services::ClipboardItem::Type::ImageData) {
            const QImage &img = items[0].image;
            if (!img.isNull()) {
                QString cacheDir =
                    QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/pasted";
                QDir().mkpath(cacheDir);
                QString filePath = QString("%1/pasted_%2_%3.png")
                                       .arg(cacheDir)
                                       .arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"))
                                       .arg(selNode->getId());
                img.save(filePath, "PNG");
                finalPath = filePath.toStdString();
            }
        }

        if (!finalPath.empty()) {
            if (selNode->getKind() == Canvas::NodeKind::ImageOutput) {
                selNode->setImagePathA(finalPath);
                selNode->setOutputImagePath(finalPath);
            } else {
                selNode->setImagePathA(finalPath);
                if (selNode->getKind() == Canvas::NodeKind::ImageViewer ||
                    selNode->getKind() == Canvas::NodeKind::ImageInput) {
                    selNode->setTitle(QFileInfo(QString::fromStdString(finalPath)).fileName().toStdString());
                }
            }
            selNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(selNode->getId());
            m_imageLoader.queueLoad(selNode->getId(), finalPath, true);
            Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
            emit statusMessageChanged(
                QString("Pasted image into %1").arg(QString::fromStdString(selNode->getTitle())));
            update();
            return;
        }
    }

    // 5. If no selected node (or couldn't paste into selected): spawn new ImageViewer node(s)
    if (!items.empty()) {
        QStringList fileList;
        std::vector<std::shared_ptr<Canvas::CanvasEntity>> newEntities;

        for (size_t i = 0; i < items.size(); ++i) {
            if (items[i].type == Services::ClipboardItem::Type::FilePath) {
                fileList.append(QString::fromStdString(items[i].filePath));
            } else if (items[i].type == Services::ClipboardItem::Type::ImageData) {
                const QImage &img = items[i].image;
                if (!img.isNull()) {
                    Canvas::EntityId id = m_scene.generateId();
                    QString cacheDir =
                        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/pasted";
                    QDir().mkpath(cacheDir);
                    QString filePath = QString("%1/pasted_%2_%3.png")
                                           .arg(cacheDir)
                                           .arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"))
                                           .arg(id);
                    img.save(filePath, "PNG");

                    float nodeW = 320.0f;
                    float nodeH = 260.0f;
                    float spawnX = dropPos.x - (nodeW * 0.5f) + static_cast<float>(i * 30);
                    float spawnY = dropPos.y - (nodeH * 0.5f) + static_cast<float>(i * 30);

                    auto node = Canvas::NodeFactory::createImageViewerNode(id, spawnX, spawnY,
                                                                           filePath.toStdString());
                    node->setSelected(true);
                    m_imageLoader.queueLoad(id, filePath.toStdString(), true);
                    m_scene.addEntity(node);
                    newEntities.push_back(node);
                }
            }
        }

        if (!fileList.isEmpty()) {
            importImageFiles(fileList, dropPos);
        } else if (!newEntities.empty()) {
            m_scene.clearSelection();
            for (auto &ent : newEntities) {
                ent->setSelected(true);
            }
            m_commandHistory.executeCommand(
                std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(newEntities)));
            Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
            emit statusMessageChanged("Pasted image into Image Viewer node");
            update();
        }
        return;
    }

    // 6. Plain text fallback: if text copied and text node selected, or spawn TextInput node
    if (!text.isEmpty()) {
        if (selNode && (selNode->getKind() == Canvas::NodeKind::TextInput ||
                        selNode->getKind() == Canvas::NodeKind::Note ||
                        selNode->getKind() == Canvas::NodeKind::PromptProcessor)) {
            selNode->setContentText(text.toStdString());
            selNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(selNode->getId());
            Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
            emit statusMessageChanged("Pasted text into selected node");
            update();
            return;
        }

        Canvas::EntityId id = m_scene.generateId();
        auto textNode = Canvas::NodeFactory::createTextInputNode(id, dropPos.x - 160.0f, dropPos.y - 90.0f,
                                                                 text.toStdString());
        m_scene.clearSelection();
        textNode->setSelected(true);
        std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {textNode};
        m_commandHistory.executeCommand(
            std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
        Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
        emit statusMessageChanged("Pasted text into new Text Input node");
        update();
    }
}

} // namespace UI
