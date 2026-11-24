#include "CanvasWidgetSupport.h"
#include "ImageInputSources.h"
#include "IconConverterLayout.h"
#include "services/ImageDrop.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <functional>

namespace UI {
namespace {
// Clipboard bitmaps are PNG-encoded and written off the GUI thread; `done` runs back on the owner's thread.
void saveClipboardImagesAsync(QObject *owner, std::vector<QImage> images, const QString &tag,
                              std::function<void(QStringList)> done) {
    const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/pasted";
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss_zzz");
    const QPointer<QObject> guard(owner);
    QThreadPool::globalInstance()->start([guard, images = std::move(images), tag, cacheDir, stamp, done = std::move(done)] {
        QDir().mkpath(cacheDir);
        QStringList paths;
        for (size_t i = 0; i < images.size(); ++i) {
            const QString path = QString("%1/pasted_%2_%3_%4.png").arg(cacheDir, stamp, tag).arg(i);
            if (!images[i].isNull() && images[i].save(path, "PNG"))
                paths << path;
        }
        if (!guard)
            return;
        QMetaObject::invokeMethod(guard.data(), [guard, paths, done] {
            if (guard)
                done(paths);
        }, Qt::QueuedConnection);
    });
}

// Lets the clipboard consumer decode the picture only when it asks for it: copying stays instant.
class LazyImageMimeData final : public QMimeData {
public:
    explicit LazyImageMimeData(QString path) : m_path(std::move(path)) {}
    bool hasFormat(const QString &format) const override {
        return format == QLatin1String("application/x-qt-image") || QMimeData::hasFormat(format);
    }
    QStringList formats() const override {
        auto list = QMimeData::formats();
        if (!list.contains("application/x-qt-image"))
            list << "application/x-qt-image";
        return list;
    }
protected:
    QVariant retrieveData(const QString &format, QMetaType type) const override {
        if (format == QLatin1String("application/x-qt-image")) {
            if (m_image.isNull())
                m_image = QImage(m_path);
            return m_image;
        }
        return QMimeData::retrieveData(format, type);
    }
private:
    QString m_path;
    mutable QImage m_image;
};

class ReplaceEditorDataCommand final : public Commands::ICommand {
    std::shared_ptr<Canvas::NodeEntity> node;
    Canvas::NodeEntity before,after;
    std::function<void()> changed;
    void apply(const Canvas::NodeEntity& state) {
        if(node->isGenerating())return;
        const auto bounds=node->getBounds();const auto z=node->getZOrder();const auto selected=node->isSelected();
        *node=state;node->setBounds(bounds);node->setZOrder(z);node->setSelected(selected);
        node->setGenerating(false);node->setHoveredEditorControl(-1);node->setHoveredImageActionBtn(-1);node->setImageAreaHovered(false);node->markDirty();
        changed();
    }
public:
    ReplaceEditorDataCommand(std::shared_ptr<Canvas::NodeEntity> target,const Canvas::NodeEntity& replacement,std::function<void()> callback)
        :node(std::move(target)),before(*node),after(replacement),changed(std::move(callback)){}
    void execute() override {apply(after);}void undo() override {apply(before);}
    std::string getName() const override {return "Replace AI Image Editor data";}
};
}

bool CanvasWidget::pasteIntoImageEditor(const std::shared_ptr<Canvas::NodeEntity>& node,bool imagesOnly) {
    if(!node||node->getKind()!=Canvas::NodeKind::ImageEditor)return false;
    const auto* mime=QApplication::clipboard()->mimeData();if(!mime)return false;
    if(!imagesOnly) {
        auto root=QJsonDocument::fromJson(mime->text().toUtf8()).object();
        const auto entities=root.value("entities").toArray();
        if(entities.size()==1 && entities.first().isObject()) {
            auto data=entities.first().toObject();
            if(data.value("type").toInt(-1)==int(Canvas::EntityType::Node)&&data.value("kind").toInt(-1)==int(Canvas::NodeKind::ImageEditor)) {
                if(node->isGenerating()){emit statusMessageChanged("Cannot replace editor data while generating");return true;}
                finishInNodeTextEdit();
                const auto own=QJsonDocument::fromJson(Serialization::SceneSerializer::serializeToByteArray(m_scene,m_camera)).object().value("entities").toArray();
                for(const auto& item:own)if(item.toObject().value("id").toInteger()==qint64(node->getId())) {
                    const auto target=item.toObject();
                    for(const char* key:{"id","x","y","width","height","zOrder","inputPorts","outputPorts"})data[key]=target.value(key);
                    break;
                }
                root["entities"]=QJsonArray{data};root["connections"]=QJsonArray{};root["camera"]=QJsonObject{};
                Canvas::CanvasScene parsed;Canvas::CanvasCamera camera;
                if(Serialization::SceneSerializer::deserializeFromByteArray(QJsonDocument(root).toJson(),parsed,camera)) {
                    auto replacement=std::dynamic_pointer_cast<Canvas::NodeEntity>(parsed.getEntity(node->getId()));
                    if(replacement && replacement->getKind()==Canvas::NodeKind::ImageEditor) {
                        m_commandHistory.executeCommand(std::make_unique<ReplaceEditorDataCommand>(node,*replacement,[this,node]{
                            syncEditorImages(node);m_readerProjectionDirty=true;
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
                        }));
                        emit statusMessageChanged("Replaced selected AI Image Editor data");return true;
                    }
                }
                emit statusMessageChanged("Invalid AI Image Editor clipboard data");return true;
            }
        }
    }
    const auto sources=Services::ImageDrop::extract(*mime);
    if(sources.image.isNull() && sources.bytes.isEmpty() && sources.urls.isEmpty() && !sources.privateUrl)return false;
    if(node->isGenerating()){emit statusMessageChanged("Cannot paste input images while generating");return true;}
    const bool bankB=Canvas::EditorCanvasPaging::sourceB(*node);
    const auto document=m_documentId;const auto id=node->getId();const auto weak=std::weak_ptr<Canvas::NodeEntity>(node);
    Services::ImageDrop::materialize(*mime,this,[this,document,id,weak,bankB](const QStringList& paths){
        const auto target=weak.lock();if(document!=m_documentId||!target||m_scene.getEntity(id)!=target||target->isGenerating())return;
        std::vector<std::string> images;for(const auto& path:paths)images.push_back(path.toStdString());
        Canvas::ImageInputSources::append(*target,images,bankB);target->markDirty();m_readerProjectionDirty=true;
        m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();
        emit statusMessageChanged(QString("Pasted %1 image(s) into Input %2").arg(images.size()).arg(bankB?"B":"A"));
    },[this](const QString& error){emit statusMessageChanged(error);});
    return true;
}

void CanvasWidget::copySelectionToClipboard() {
    auto selected = m_scene.getSelectedEntities();
    if (selected.empty())
        return;

    // Nodeless images: copy the picture itself (and its files), not the entity data.
    {
        QList<QUrl> urls;
        QImage first;
        QString firstPath;
        bool onlyImages = true;
        for (const auto &entity : selected) {
            const auto image = std::dynamic_pointer_cast<Canvas::ImageEntity>(entity);
            if (!image || image->isTextFrame()) { onlyImages = false; break; }
            const auto path = QString::fromStdString(image->getFilePath());
            if (!path.isEmpty() && QFile::exists(path)) {
                urls << QUrl::fromLocalFile(path);
                if (firstPath.isEmpty()) firstPath = path;
            } else if (selected.size() == 1 && image->hasInlinePixelData()) {
                const auto &raw = image->getRawPixelData();
                QImage inl(raw.data(), image->getOriginalWidth(), image->getOriginalHeight(),
                           image->getOriginalWidth() * 4, QImage::Format_RGBA8888);
                first = inl.copy();
            } else { onlyImages = false; break; }
        }
        if (onlyImages && (!first.isNull() || !urls.isEmpty())) {
            QMimeData *mime = (first.isNull() && !firstPath.isEmpty()) ? new LazyImageMimeData(firstPath) : new QMimeData;
            if (!first.isNull()) mime->setImageData(first);
            if (!urls.isEmpty()) mime->setUrls(urls);
            QApplication::clipboard()->setMimeData(mime);
            emit statusMessageChanged(selected.size() == 1 ? "Image copied to clipboard"
                                                           : QString("Copied %1 images to clipboard").arg(selected.size()));
            return;
        }
    }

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

// Same as the header's Duplicate Node: an empty copy of each selected node next to the original.
void CanvasWidget::duplicateSelectedNodes() {
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> copies;
    for (const auto &entity : m_scene.getSelectedEntities()) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node)
            continue;
        const auto bounds = node->isHosted() ? node->restoreBounds() : node->getBounds();
        if (auto cloned = Canvas::NodeFactory::createNode(node->getKind(), m_scene.generateId(), bounds.x + 30.0f,
                                                          bounds.y + 30.0f, node->getTitle()))
            copies.push_back(cloned);
    }
    if (copies.empty())
        return;
    m_scene.clearSelection();
    for (const auto &copy : copies)
        copy->setSelected(true);
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(copies)));
    emit statusMessageChanged("Duplicated node");
}

void CanvasWidget::dockSelectedNodes(Canvas::DockSlot slot) {
    for (const auto &entity : m_scene.getSelectedEntities())
        if (const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity))
            dockNode(node, slot);
}

void CanvasWidget::pasteImagesWithoutNodes() {
    const auto items = m_clipboardService.extractClipboardItems();
    QStringList files;
    std::vector<QImage> bitmaps;
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].type == Services::ClipboardItem::Type::FilePath) {
            files.append(QString::fromStdString(items[i].filePath));
        } else if (items[i].type == Services::ClipboardItem::Type::ImageData && !items[i].image.isNull()) {
            bitmaps.push_back(items[i].image);
        }
    }
    if (files.isEmpty() && bitmaps.empty()) {
        emit statusMessageChanged("Clipboard has no image to paste");
        return;
    }
    const QPoint local = mapFromGlobal(QCursor::pos());
    const QPoint screen = rect().contains(local) ? local : QPoint(width() / 2, height() / 2);
    const auto world = m_camera.screenToWorld(float(screen.x()), float(screen.y()), float(width()), float(height()));
    if (bitmaps.empty()) {
        importImagesAsEntities(files, world);
        return;
    }
    emit statusMessageChanged("Pasting image…");
    const auto document = m_documentId;
    saveClipboardImagesAsync(this, std::move(bitmaps), "n", [this, document, files, world](QStringList saved) {
        if (document != m_documentId)
            return;
        importImagesAsEntities(files + saved, world);
    });
}

void CanvasWidget::pasteFromClipboard(const std::optional<Canvas::Point2D> &targetPos) {
    const auto selection=m_scene.getSelectedEntities();
    if(selection.size()==1 && pasteIntoImageEditor(std::dynamic_pointer_cast<Canvas::NodeEntity>(selection.front())))return;
    // 1. Check if clipboard has serialized node graph JSON
    QString text = QApplication::clipboard()->text().trimmed();
    // A copied group comes back as a group (frame and wires included).
    if (text.startsWith("{") && isGroupPayload(text.toUtf8()) && insertGroupPayload(text.toUtf8(), targetPos)) {
        emit statusMessageChanged("Pasted group from clipboard");
        return;
    }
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

    if (selNode && selNode->getKind()==Canvas::NodeKind::IconConverter && !items.empty()) {
        // Ctrl+V on an Icon Converter: the picture goes to the frame under the pointer, else it is sorted like a drop.
        const Canvas::IconConverterLayout layout(*selNode);
        const int hovered = selNode->getHoveredEditorControl();
        int cell = -1;
        if (hovered >= 100 && hovered < 100 + int(layout.cells.size())) cell = hovered - 100;
        else if (hovered >= Canvas::IconConverterLayout::CopyBase && hovered < Canvas::IconConverterLayout::CopyBase + int(layout.cells.size()))
            cell = hovered - Canvas::IconConverterLayout::CopyBase;
        const QPointF at = cell >= 0 ? layout.cells[cell].center() : QPointF(-1, -1);
        QStringList files;
        std::vector<QImage> bitmaps;
        for (const auto &item : items) {
            if (item.type == Services::ClipboardItem::Type::FilePath) files << QString::fromStdString(item.filePath);
            else if (item.type == Services::ClipboardItem::Type::ImageData && !item.image.isNull()) bitmaps.push_back(item.image);
        }
        if (!files.isEmpty()) {
            dropIconConverterFiles(selNode, files, at);
        } else if (!bitmaps.empty()) {
            emit statusMessageChanged("Pasting image…");
            const auto document = m_documentId;
            const auto weakNode = std::weak_ptr<Canvas::NodeEntity>(selNode);
            saveClipboardImagesAsync(this, std::move(bitmaps), QString::number(selNode->getId()),
                                     [this, document, weakNode, at](QStringList saved) {
                                         const auto target = weakNode.lock();
                                         if (document != m_documentId || !target || saved.isEmpty() || m_scene.getEntity(target->getId()) != target) return;
                                         dropIconConverterFiles(target, saved, at, false);
                                     });
        }
        return;
    }
    if (selNode && selNode->getKind()==Canvas::NodeKind::ImageInput && !items.empty()) {        pasteImageInputFiles(selNode);return;
    }
    if (selNode && selNode->getKind()==Canvas::NodeKind::PromptProcessor && !items.empty() &&
        Core::Text::PromptProcessorNodeState::fromNode(*selNode).isMultiview()) {
        pastePromptProcessorImage(selNode);return;
    }
    // If an image-compatible node is selected and we have an image in clipboard:
    if (selNode && !items.empty()) {
        auto applyPath = [this, selNode](const std::string &finalPath) {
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
        };
        if (items[0].type == Services::ClipboardItem::Type::FilePath) {
            applyPath(items[0].filePath);
            return;
        }
        if (items[0].type == Services::ClipboardItem::Type::ImageData && !items[0].image.isNull()) {
            emit statusMessageChanged("Pasting image…");
            const auto document = m_documentId;
            const auto weakNode = std::weak_ptr<Canvas::NodeEntity>(selNode);
            saveClipboardImagesAsync(this, {items[0].image}, QString::number(selNode->getId()),
                                     [this, document, weakNode, applyPath](QStringList saved) {
                                         const auto target = weakNode.lock();
                                         if (document != m_documentId || !target || saved.isEmpty() ||
                                             m_scene.getEntity(target->getId()) != target)
                                             return;
                                         applyPath(saved.first().toStdString());
                                     });
            return;
        }
    }

    // 5. If no selected node (or couldn't paste into selected): spawn new ImageViewer node(s)
    if (!items.empty()) {
        QStringList fileList;
        std::vector<QImage> bitmaps;
        for (const auto &item : items) {
            if (item.type == Services::ClipboardItem::Type::FilePath)
                fileList.append(QString::fromStdString(item.filePath));
            else if (item.type == Services::ClipboardItem::Type::ImageData && !item.image.isNull())
                bitmaps.push_back(item.image);
        }
        if (!fileList.isEmpty()) {
            importImageFiles(fileList, dropPos);
        } else if (!bitmaps.empty()) {
            emit statusMessageChanged("Pasting image…");
            const auto document = m_documentId;
            saveClipboardImagesAsync(this, std::move(bitmaps), "v", [this, document, dropPos](QStringList saved) {
                if (document == m_documentId && !saved.isEmpty())
                    importImageFiles(saved, dropPos);
            });
        }
        return;
    }

    // 6. Plain text fallback: if text copied and text node selected, or spawn TextInput node
    if (!text.isEmpty()) {
        if (selNode && selNode->getKind() == Canvas::NodeKind::PromptProcessor) {
            auto state = Core::Text::PromptProcessorNodeState::fromNode(*selNode);
            (state.isMultiview() ? state.multiviewPrompt : state.inputPrompt) = text.toStdString();
            state.saveToNode(*selNode);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(selNode->getId());
            Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
            emit statusMessageChanged("Pasted text into selected node");
            update();
            return;
        }
        if (selNode && (selNode->getKind() == Canvas::NodeKind::TextInput ||
                        selNode->getKind() == Canvas::NodeKind::Note)) {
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
