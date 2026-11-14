#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"
#include "ImageInputOutputSelection.h"
#include "ImageInputSources.h"
#include "services/DataReaderPayload.h"
#include "services/ImageDrop.h"
#include <QThreadPool>
#include <QPointer>
#include <QDesktopServices>
namespace UI {
void CanvasWidget::refreshImageInputSources(){
    std::set<Canvas::EntityId> visited;
    std::function<void(std::shared_ptr<Canvas::NodeEntity>)> refresh=[&](auto node){
        if(!node||!visited.insert(node->getId()).second)return;
        if(node->getKind()==Canvas::NodeKind::ImageViewer){
            if(!node->findPort("out_text"))node->addOutputPort("out_text","Text",Canvas::PortDataType::Text);
            if(!node->getInputPorts().empty()){
                const auto links=m_scene.getConnectionsForNode(node->getId());
                for(const auto& c:links)if(c->getToNodeId()==node->getId())m_scene.removeConnection(c->getId());
                node->clearInputPorts();
            }return;
        }
        if(node->getKind()!=Canvas::NodeKind::ImageInput)return;
        if(!node->findPort("in_image"))node->addInputPort("in_image","Images",Canvas::PortDataType::Image);
        std::vector<std::string> images;
        for(const auto& c:Services::DataReaderPayload::inputs(m_scene,node->getId())){
            if(c->getToPortId()!="in_image")continue;
            refresh(std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId())));
            Services::DataReaderPayload::State state;
            Services::DataReaderPayload::append(state,Services::DataReaderPayload::snapshot(m_scene,c->getFromNodeId(),c->getFromPortId()));
            images.insert(images.end(),state.images.begin(),state.images.end());
        }
        const auto version=node->getVersion();Canvas::ImageInputSources::setLinked(*node,images);
        if(version!=node->getVersion()){m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());scheduleImageInputPreview(node);}
    };
    for(const auto& [id,entity]:m_scene.getAllEntities())refresh(std::dynamic_pointer_cast<Canvas::NodeEntity>(entity));
}
void CanvasWidget::embedConnectedImages(const std::shared_ptr<Canvas::NodeEntity>& node,bool b){
    auto local=Canvas::ImageInputSources::manual(*node,b);
    const auto linked=Canvas::ImageInputSources::read(*node,Canvas::ImageInputSources::key(*node,b,true));
    local.insert(local.end(),linked.begin(),linked.end());
    Canvas::ImageInputSources::store(*node,Canvas::ImageInputSources::key(*node,b),local);
    Canvas::ImageInputSources::store(*node,Canvas::ImageInputSources::key(*node,b,true),{});
    Canvas::ImageInputSources::apply(*node,b);
    const auto links=m_scene.getConnectionsForNode(node->getId());
    for(const auto& c:links)if(c->getToNodeId()==node->getId()&&(c->getDataType()==Canvas::PortDataType::Image||c->getDataType()==Canvas::PortDataType::Svg||c->getDataType()==Canvas::PortDataType::Any)&&
        (node->getKind()==Canvas::NodeKind::ImageInput||(b?c->getToPortId()=="in_image_b":c->getToPortId()!="in_image_b")))m_scene.removeConnection(c->getId());
    if(node->getKind()==Canvas::NodeKind::ImageEditor)syncEditorImages(node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
}
void CanvasWidget::scheduleImageInputPreview(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getImageInputMode() < 1 || node->getImageInputMode() > 3 ||
        node->getImagePathA().empty())
        return;
    const auto revision = node->getProperty("input_revision", "0");
    const auto document = m_documentId;
    const auto id = node->getId();
    const auto weak = std::weak_ptr<Canvas::NodeEntity>(node);
    QTimer::singleShot(180, this, [this, weak, revision, document, id] {
        auto origin = weak.lock();
        if (!origin || document != m_documentId || m_scene.getEntity(id) != origin ||
            origin->getProperty("input_revision", "0") != revision ||
            origin->getProperty("input_prepared_revision", "") == revision)
            return;
        prepareImageInputAssets(origin);
    });
}
void CanvasWidget::appendImageInputFiles(const std::shared_ptr<Canvas::NodeEntity> &node,
                                         const QStringList &files) {
    if (!node)
        return;
    auto paths = Canvas::ImageInputSources::manual(*node);
    int first = -1;
    for (const auto &path : files) {
        if (!QFileInfo(path).isFile())
            continue;
        auto value = path.toStdString();
        if (std::find(paths.begin(), paths.end(), value) != paths.end())
            continue;
        if (first < 0)
            first = int(paths.size());
        paths.push_back(value);
    }
    if (first < 0)
        return;
    Canvas::ImageInputSources::setManual(*node,paths);
    first+=Canvas::ImageInputSources::linkedCount(*node);
    node->setSelectedBatchIndex(first);
    node->setImagePathA(node->getBatchFiles()[first]);
    node->setProperty("input_page",
                      std::to_string((first / Canvas::ImageInputLayout(*node).visibleSources()) *
                                     Canvas::ImageInputLayout(*node).visibleSources()));
    node->setProperty(
        "input_revision",
        std::to_string(QString::fromStdString(node->getProperty("input_revision", "0")).toULongLong() + 1));
    node->setGeneratedSlicePaths({});
    node->markDirty();
    syncAllEditorNodes();
    update();
    scheduleImageInputPreview(node);
}
void CanvasWidget::pasteImageInputFiles(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    const auto *mime = QApplication::clipboard()->mimeData();
    QStringList localPaths;
    for (const auto &url : mime->urls()) {
        if (!url.isLocalFile())
            continue;
        QImageReader reader(url.toLocalFile());
        if (reader.canRead())
            localPaths << url.toLocalFile();
    }
    // File references take precedence over a clipboard's secondary decoded image.
    // Preserve original JPEG/WebP bytes instead of encoding a duplicate PNG.
    if (!localPaths.isEmpty()) {
        appendImageInputFiles(node, localPaths);
        return;
    }
    const auto document = m_documentId;
    const auto id = node->getId();
    const auto weak = std::weak_ptr<Canvas::NodeEntity>(node);
    Services::ImageDrop::materialize(
        *mime, this,
        [this, document, id, weak](const QStringList &paths) {
            auto origin = weak.lock();
            if (document != m_documentId || !origin || m_scene.getEntity(id) != origin)
                return;
            appendImageInputFiles(origin, paths);
        },
        [this](const QString &message) { emit statusMessageChanged(message); });
}
void CanvasWidget::prepareImageInputAssets(const std::shared_ptr<Canvas::NodeEntity> &node, int action,
                                           int modeOverride) {
    if (!node || node->isGenerating())
        return;
    auto config = std::make_shared<Canvas::NodeEntity>(*node);
    if (modeOverride >= 0 && modeOverride!=config->getImageInputMode()) {
        config->setProperty("input_prepared_revision", "");
        config->setImageInputMode(modeOverride);
    }
    const int preparedMode=config->getImageInputMode();
    const auto revision = node->getProperty("input_revision", "0");
    const auto token = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    node->setGenerating(true);
    node->setProperty("input_token", token);
    node->markDirty();
    update();
    const auto document = m_documentId;
    const auto id = node->getId();
    const auto weak = std::weak_ptr<Canvas::NodeEntity>(node);
    const auto root =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/input-assets";
    QPointer<CanvasWidget> guard(this);
    QThreadPool::globalInstance()->start([guard, config, root, weak, document, id, revision, token, preparedMode,
                                          action] {
        auto result = Services::ImageInputService::prepare(*config, root);
        const auto zip=action==1?Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip,
            Services::ImageInputService::archiveName(*config,int(result.frames.size()))):QString();
        // Export remains on the worker; GUI receives only local path references.
        if (action == 1 && result.error.isEmpty()) {
            if (zip.isEmpty())
                result.error = "Cannot create ZIP output path.";
            else
                result.error = Services::exportFramesZip(result.frames, zip,QString::fromStdString(config->getAssetName())).error;
        }
        if (!guard)
            return;
        QMetaObject::invokeMethod(
            guard,
            [guard, result, zip, weak, document, id, revision, token, action, preparedMode] {
                if (!guard)
                    return;
                auto origin = weak.lock();
                if (document != guard->m_documentId || !origin || guard->m_scene.getEntity(id) != origin ||
                    origin->getProperty("input_token", "") != token)
                    return;
                origin->setGenerating(false);
                if(action==1 && result.error.isEmpty())origin->setProperty("input_export_zip",zip.toStdString());
                if (origin->getProperty("input_revision", "0") != revision) {
                    origin->markDirty();
                    guard->update();
                    emit guard->statusMessageChanged("Input changed; process the updated selection.");
                    guard->scheduleImageInputPreview(origin);
                    return;
                }
                if (!result.error.isEmpty()) {
                    origin->markDirty();
                    guard->update();
                    emit guard->statusMessageChanged(result.error);
                    return;
                }
                std::vector<std::string> paths;
                for (const auto &frame : result.frames)
                    paths.push_back(frame.path.toStdString());
                origin->setGeneratedSlicePaths(paths);
                origin->setProperty("input_result_groups",QJsonDocument(result.groups).toJson(QJsonDocument::Compact).toStdString());
                origin->setProperty("input_prepared_revision", revision);
                origin->setProperty("input_prepared_mode",std::to_string(preparedMode));
                origin->setProperty("input_result_page", "0");
                origin->markDirty();
                if (action == 2) {
                    auto note = Canvas::NodeFactory::createNoteNode(
                        guard->m_scene.generateId(), origin->getBounds().x + origin->getBounds().width + 40,
                        origin->getBounds().y);
                    Core::Text::NoteNodeState state;
                    state.text = "Images from " + origin->getTitle();
                    state.activeTab = "reference";
                    for (const auto &frame : result.frames) {
                        Core::Text::NoteReferenceItem item;
                        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
                        item.image = frame.path.toStdString();
                        item.caption = QString("Frame #%1").arg(frame.frame).toStdString();
                        state.references.push_back(item);
                    }
                    state.saveToNode(*note);
                    guard->m_scene.clearSelection();
                    note->setSelected(true);
                    guard->m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(
                        &guard->m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{note}));
                } else if (action == 3) {
                    QStringList files;
                    for (const auto &frame : result.frames)
                        files << frame.path;
                    const auto b = origin->getBounds();
                    guard->importImagesAsEntities(files, {b.x + b.width + 380.f, b.y + 320.f});
                }
                guard->syncAllEditorNodes();
                guard->m_readerProjectionDirty=true;
                guard->update();
                emit guard->statusMessageChanged(
                    action == 1 ? "Exported original-resolution assets: " + zip
                                : QString("Prepared %1 original-resolution assets").arg(paths.size()));
            },
            Qt::QueuedConnection);
    });
}
bool CanvasWidget::navigateImageInput(const std::shared_ptr<Canvas::NodeEntity> &node,int delta){
    const auto paths=node->getBatchFiles();
    if(paths.size()<2)return false;
    const int index=(std::clamp(node->getSelectedBatchIndex(),0,int(paths.size())-1)+delta+int(paths.size()))%int(paths.size());
    node->setSelectedBatchIndex(index);
    node->setImagePathA(paths[index]);
    const Canvas::ImageInputLayout layout(*node);
    node->setProperty("input_page",std::to_string(index/layout.columns()*layout.columns()));
    if(node->getImageInputMode()>=1&&node->getImageInputMode()<=3){
        node->setGeneratedSlicePaths({});
        node->setProperty("input_revision",std::to_string(QString::fromStdString(node->getProperty("input_revision","0")).toULongLong()+1));
    }
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    scheduleImageInputPreview(node);
    return true;
}
bool CanvasWidget::handleImageInputBodyPress(const std::shared_ptr<Canvas::NodeEntity> &n, float x, float y,
                                             QMouseEvent *event, const Canvas::Point2D &world) {
    using L = Canvas::ImageInputLayout;
    L l(*n);
    QPointF pt(x, y);
    int c = l.controlAt(pt, n->getImageInputMode());
    if(c>=L::InputPreviewMinus&&c<=L::OutputPreviewPlus) {
        const bool output=c>=L::OutputPreviewMinus;
        Canvas::GalleryPreviewSize::change(*n,output,72,(c%2)?1:-1);
        n->setProperty(output?"input_result_page":"input_page","0");
        m_imageRenderer->getNodeUiRenderer().invalidateNode(n->getId());update();return true;
    }
    if(c==L::ToggleModes){
        n->setProperty("input_modes_collapsed",l.modesCollapsed?"0":"1");
        Rendering::ToggleAnimationManager::instance().animate(n->getId(),9200,l.modesCollapsed,[canvas=QPointer<CanvasWidget>(this),id=n->getId()]{
            if(canvas){canvas->m_imageRenderer->getNodeUiRenderer().invalidateNode(id);canvas->update();}
        });
        m_imageRenderer->getNodeUiRenderer().invalidateNode(n->getId());update();return true;
    }
    if(c==L::PreviewPrevious||c==L::PreviewNext){navigateImageInput(n,c==L::PreviewNext?1:-1);return true;}
    if(c==L::EmbedImages){embedConnectedImages(n);return true;}
    if(c==L::RotateLeft||c==L::RotateRight){
        const int localIndex=n->getSelectedBatchIndex()-Canvas::ImageInputSources::linkedCount(*n);
        auto paths=Canvas::ImageInputSources::manual(*n);
        if(localIndex<0||localIndex>=int(paths.size())){emit statusMessageChanged("Connected images cannot be rotated here");return true;}
        const QImage source(QString::fromStdString(paths[localIndex]));
        if(source.isNull())return true;
        QTransform turn;turn.rotate(c==L::RotateRight?90:-90);
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/input-assets/rotated";
        QDir().mkpath(dir);
        const auto target=dir+"/"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";
        if(!source.transformed(turn,Qt::SmoothTransformation).save(target)){emit statusMessageChanged("Cannot save the rotated image");return true;}
        paths[localIndex]=target.toStdString();
        Canvas::ImageInputSources::setManual(*n,paths);
        n->setGeneratedSlicePaths({});
        n->setProperty("input_revision",std::to_string(QString::fromStdString(n->getProperty("input_revision","0")).toULongLong()+1));
        n->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(n->getId());
        update();scheduleImageInputPreview(n);syncAllEditorNodes();
        return true;
    }
    if(c>=L::SourceBase&&c<L::ResultBase){const int index=l.sourceOffset+c-L::SourceBase;
        if(!Canvas::ImageInputSources::linked(*n,index)&&l.sourceClose(c-L::SourceBase).contains(pt)){n->setSelectedBatchIndex(index);c=L::RemoveImage;}
    }
    auto change = [&] {
        n->setGeneratedSlicePaths({});
        n->setProperty(
            "input_revision",
            std::to_string(QString::fromStdString(n->getProperty("input_revision", "0")).toULongLong() + 1));
        n->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(n->getId());
        update();
        scheduleImageInputPreview(n);
    };
    if (c >= 0 && c <= 4) {
        n->setImageInputMode(c);
        const auto bounds = n->getBounds();
        if (bounds.width < 640 || bounds.height < 960)
            m_scene.updateEntityBounds(n->getId(), {bounds.x, bounds.y, std::max(640.f, bounds.width),
                                                    std::max(960.f, bounds.height)});
        change();
        return true;
    }
    if (c == L::AddImages || (n->getImagePathA().empty() && l.dropZone().contains(pt))) {
        const auto files = QFileDialog::getOpenFileNames(
            this, "Add images", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
            "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff *.svg)");
        appendImageInputFiles(n, files);
        return true;
    }
    if (c == L::CopyImage) { // copy the selected input image to the clipboard
        const QImage image(QString::fromStdString(n->getImagePathA()));
        if (!image.isNull()) {
            QApplication::clipboard()->setImage(image);
            emit statusMessageChanged("Image copied to clipboard");
        }
        return true;
    }
    if (c == L::PasteImages) {
        pasteImageInputFiles(n);
        return true;
    }
    if (c == L::ClearImages) {
        Canvas::ImageInputSources::setManual(*n,{});
        n->setSelectedBatchIndex(0);
        change();
        syncAllEditorNodes();
        return true;
    }
    if (c == L::RemoveImage) {
        auto paths = Canvas::ImageInputSources::manual(*n);
        const int localIndex=n->getSelectedBatchIndex()-Canvas::ImageInputSources::linkedCount(*n);
        if(localIndex<0||localIndex>=int(paths.size()))return true;
        int i = localIndex;
        if (!paths.empty())
            paths.erase(paths.begin() + i);
        i = std::min(i, std::max(0, int(paths.size()) - 1));
        Canvas::ImageInputSources::setManual(*n,paths);
        n->setSelectedBatchIndex(i+Canvas::ImageInputSources::linkedCount(*n));
        if(!paths.empty())n->setImagePathA(paths[i]);
        Canvas::ImageInputSources::apply(*n);
        change();
        syncAllEditorNodes();
        return true;
    }
    if (c == L::PreviousImages || c == L::NextImages || c == L::ResultsPrevious || c == L::ResultsNext) {
        bool result = c == L::ResultsPrevious || c == L::ResultsNext;
        const auto key = result ? "input_result_page" : "input_page";
        int page = result ? l.resultOffset : l.sourceOffset;
        int count = result ? int(n->getGeneratedSlicePaths().size()) : int(n->getBatchFiles().size());
        if (result && n->getImageInputMode() == 0)
            count = int(n->getBatchFiles().size());
        page = std::clamp(page + ((c == L::NextImages || c == L::ResultsNext) ? 1 : -1) * l.columns(result),
                          0, l.maxOffset(result));
        n->setProperty(key, std::to_string(page));
        n->markDirty();
        update();
        return true;
    }
    if (c == L::SourceScroll || c == L::ResultScroll) {
        setProperty("inputScrollNode", QVariant::fromValue(qulonglong(n->getId())));
        setProperty("inputScrollResult", c == L::ResultScroll);
        const auto thumb = l.scrollThumb(c == L::ResultScroll);
        setProperty("inputScrollGrab", thumb.contains(pt) ? pt.y() - thumb.y() : thumb.height() / 2.);
        mouseMoveEvent(event);
        return true;
    }
    if (c == L::PreviewSettingsDivider) {
        setProperty("inputLowerResizeNode", QVariant::fromValue(qulonglong(n->getId())));
        setProperty("inputLowerResizeStartY", world.y);
        setProperty("inputLowerResizeStartHeight", l.lowerSectionHeight);
        event->accept();
        return true;
    }
    if (c >= L::SourceBase && c < L::ResultBase) {
        auto paths = n->getBatchFiles();
        int i = l.sourceOffset + c - L::SourceBase;
        if (i >= 0 && i < int(paths.size())) {
            n->setSelectedBatchIndex(i);
            n->setImagePathA(paths[i]);
            if (n->getImageInputMode() == 2 || n->getImageInputMode() == 3)
                change();
            else {
                n->markDirty();
                update();
            }
            n->setProperty("input_drag_path", paths[i]);
            n->setProperty("input_drag_bank","source");
            m_dragImageCandidateNodeId = n->getId();
            m_dragImageStartPos = event->pos();
        }
        return true;
    }
    if (c >= L::ResultActionBase) { // output thumbnail: download / copy / detach to canvas (nodeless)
        const auto paths = n->getImageInputMode() == 0 ? n->getBatchFiles() : n->getGeneratedSlicePaths();
        const int slot = (c - L::ResultActionBase) / 3, action = (c - L::ResultActionBase) % 3;
        const int i = l.resultIndex(l.resultOffset + slot);
        if (i < 0 || i >= int(paths.size()))
            return true;
        const auto path = QString::fromStdString(paths[i]);
        if (action == 0) {
            QString error;
            const auto saved = Services::StoragePaths::copyFile(path, Services::StoragePaths::Category::Images, &error, QString::fromStdString(n->getTitle()));
            emit statusMessageChanged(saved.isEmpty() ? error : "Saved image to: " + saved);
        } else if (action == 1) {
            const QImage image(path);
            if (!image.isNull()) {
                QApplication::clipboard()->setImage(image);
                emit statusMessageChanged("Image copied to clipboard");
            }
        } else {
            const auto bounds = n->getBounds();
            importImagesAsEntities({path}, {bounds.right() + 30.f + bounds.width * .5f, bounds.y + bounds.height * .5f});
        }
        return true;
    }
    if (c >= L::ResultBase) {
        auto paths = n->getImageInputMode() == 0 ? n->getBatchFiles() : n->getGeneratedSlicePaths();
        int i = l.resultIndex(l.resultOffset + c - L::ResultBase);
        if (i >= 0 && i < int(paths.size())) {
            if(l.resultCheckbox(c-L::ResultBase).contains(pt)){
                Canvas::ImageInputOutputSelection::toggle(*n,paths[i]);
                m_readerProjectionDirty=true;syncAllEditorNodes();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(n->getId());update();return true;
            }
            n->setProperty("input_drag_path", paths[i]);
            n->setProperty("input_drag_bank","result");
            m_dragImageCandidateNodeId = n->getId();
            m_dragImageStartPos = event->pos();
        }
        return true;
    }
    if (c == L::AssetNameField) {
        startInNodeTextEdit(n, "asset_name", pt);
        return true;
    }
    if(c==L::OpenZipFolder) {
        const auto path=QString::fromStdString(n->getProperty("input_export_zip",""));
        if(QFileInfo::exists(path))QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
        return true;
    }
    if (c == L::ProcessImages || c == L::ProcessBatchOutput || c == L::DownloadZip || c == L::SendToNote || c == L::SendToCanvas) {
        prepareImageInputAssets(n, c == L::DownloadZip ? 1 : c == L::SendToNote ? 2 : c == L::SendToCanvas ? 3 : 0);
        return true;
    }
    if (c == L::ToggleIncludeOrig) {
        if(n->isGenerating())return true;
        n->setIncludeOriginal(!n->isIncludeOriginal());
        if(!n->getGeneratedSlicePaths().empty() && n->getProperty("input_prepared_revision","")==n->getProperty("input_revision","0"))
            prepareImageInputAssets(n);
        else {n->markDirty();update();}
        return true;
    }
    if (handleImageInputSettingsPress(n, x, y, event, world))
        return true;
    return handleImageInputPreviewPress(n, x, y, event, world);
}
} // namespace UI
