#include "ThreeDGeneratorLayout.h"
#include "CanvasWidgetSupport.h"
#include "services/ImageDrop.h"
#include "services/MediaFiles.h"
#include "NoteLayout.h"
#include "ImageInputSources.h"
#include "ImageInputLayout.h"
#include "PromptProcessorLayout.h"
#include "IconConverterLayout.h"
#include "app/Localization.h"
#include "app/LiveImageDropMenu.h"
#include "app/CatalogDragMime.h"
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>

namespace UI {
namespace {
QString droppedGlb(const QMimeData* mime) {
    if (!mime) return {};
    const auto urls = mime->urls();
    if (urls.size() != 1 || !urls.first().isLocalFile()) return {};
    const QFileInfo file(urls.first().toLocalFile());
    return file.suffix().compare("glb",Qt::CaseInsensitive)==0 && file.isFile()
        ? file.absoluteFilePath() : QString{};
}
void acceptImageDrop(QDropEvent* event) {
    if(event->possibleActions()&Qt::CopyAction){event->setDropAction(Qt::CopyAction);event->accept();}
    else event->acceptProposedAction();
}
}

void CanvasWidget::dragEnterEvent(QDragEnterEvent *event) {
    if (!droppedGlb(event->mimeData()).isEmpty()) { acceptImageDrop(event); return; }
    if (event->mimeData() && event->mimeData()->hasFormat(kCatalogSpawnMime)) {event->setDropAction(Qt::CopyAction);event->accept();return;}
    if (event->mimeData() && Services::ImageDrop::canAccept(*event->mimeData())) {
        acceptImageDrop(event);
        setProperty("imageDragDocument",m_documentId);
        auto* timer=findChild<QTimer*>("imageDragHoverTimer",Qt::FindDirectChildrenOnly);
        if(!timer) {
            timer=new QTimer(this);timer->setObjectName("imageDragHoverTimer");timer->setInterval(40);
            connect(timer,&QTimer::timeout,this,[this]{
                const auto p=mapFromGlobal(QCursor::pos());
                if(!rect().contains(p)||property("imageDragDocument").toString()!=m_documentId){stopImageDropHover();return;}
                updateImageDropHover(p,QGuiApplication::queryKeyboardModifiers());
            });
        }
        timer->start();updateImageDropHover(event->position().toPoint(),event->modifiers());
    }
}

void CanvasWidget::dragMoveEvent(QDragMoveEvent *event) {
    if (!droppedGlb(event->mimeData()).isEmpty()) { acceptImageDrop(event); return; }
    if (event->mimeData() && event->mimeData()->hasFormat(kCatalogSpawnMime)) {event->setDropAction(Qt::CopyAction);event->accept();return;}
    acceptImageDrop(event);
    updateImageDropHover(event->position().toPoint(),event->modifiers());
}

void CanvasWidget::dragLeaveEvent(QDragLeaveEvent* event) {
    auto* picker=findChild<QWidget*>("liveImageDropMenu",Qt::FindDirectChildrenOnly);
    if(!picker||!picker->isVisible()||!picker->geometry().contains(mapFromGlobal(QCursor::pos())))stopImageDropHover();
    event->accept();
}

void CanvasWidget::stopImageDropHover() {
    if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(property("imageSourceHoverNode").toULongLong()))){
        node->setProperty("image_drop_hover","0");
        if(node->getKind()==Canvas::NodeKind::PromptProcessor)m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        if(node->getProperty("icon_drop_hover","0")!="0"){node->setProperty("icon_drop_hover","0");m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());}
    }
    setProperty("imageSourceHoverNode",QVariant());update();
    if(auto* timer=findChild<QTimer*>("imageDragHoverTimer",Qt::FindDirectChildrenOnly))timer->stop();
    if(auto* picker=findChild<QWidget*>("liveImageDropMenu",Qt::FindDirectChildrenOnly))picker->hide();
    StyledTooltip::hideCanvasTooltip();
}

void CanvasWidget::updateImageDropHover(QPoint position,Qt::KeyboardModifiers modifiers) {
    const int mode=QSettings("PromptModifier2","PromptModifierApp").value("interface/image_drop_menu",1).toInt();
    auto* picker=static_cast<LiveImageDropMenu*>(findChild<QWidget*>("liveImageDropMenu",Qt::FindDirectChildrenOnly));
    const bool shift=modifiers&Qt::ShiftModifier;
    if(mode==2&&shift&&picker&&picker->isVisible()&&picker->geometry().contains(position))return;
    const auto world=m_camera.screenToWorld(float(position.x()),float(position.y()),float(width()),float(height()));
    const auto hovered=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(world.x,world.y));
    const auto previous=property("imageSourceHoverNode").toULongLong();
    if(auto old=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(previous));old&&(!hovered||hovered->getId()!=previous)){
        old->setProperty("image_drop_hover","0");
        if(old->getKind()==Canvas::NodeKind::PromptProcessor)m_imageRenderer->getNodeUiRenderer().invalidateNode(old->getId());
        if(old->getProperty("icon_drop_hover","0")!="0"){old->setProperty("icon_drop_hover","0");m_imageRenderer->getNodeUiRenderer().invalidateNode(old->getId());}
    }
    if(hovered&&hovered->getKind()==Canvas::NodeKind::PromptProcessor){
        const Canvas::PromptProcessorLayout l(*hovered);
        const bool inside=l.multiview&&l.imagePanel().contains(QPointF(world.x-hovered->getBounds().x,world.y-hovered->getBounds().y));
        if(hovered->getProperty("image_drop_hover","0")!=(inside?"1":"0")){hovered->setProperty("image_drop_hover",inside?"1":"0");m_imageRenderer->getNodeUiRenderer().invalidateNode(hovered->getId());}
        setProperty("imageSourceHoverNode",QVariant::fromValue<qulonglong>(hovered->getId()));update();
    }
    if(hovered&&hovered->getKind()==Canvas::NodeKind::IconConverter){
        // Highlight the size frame under the cursor so the drop target is obvious.
        const Canvas::IconConverterLayout l(*hovered);
        const int cell=l.cellAt(world.x-hovered->getBounds().x,world.y-hovered->getBounds().y);
        const std::string value=cell>=0?std::to_string(Canvas::IconConverterLayout::displaySizes()[cell]):"0";
        if(hovered->getProperty("icon_drop_hover","0")!=value){hovered->setProperty("icon_drop_hover",value);m_imageRenderer->getNodeUiRenderer().invalidateNode(hovered->getId());}
        setProperty("imageSourceHoverNode",QVariant::fromValue<qulonglong>(hovered->getId()));update();
    }
    if(hovered&&(hovered->getKind()==Canvas::NodeKind::ImageInput||hovered->getKind()==Canvas::NodeKind::ImageEditor)){
        const QPointF p(world.x-hovered->getBounds().x,world.y-hovered->getBounds().y);
        bool inside=false;
        if(hovered->getKind()==Canvas::NodeKind::ImageInput){
            const Canvas::ImageInputLayout l(*hovered);
            inside=l.sourceCount-l.sourceOffset>=0&&l.sourceCount-l.sourceOffset<l.visibleSources()&&l.addTile().contains(p);
        }else{
            const int index=Canvas::EditorCanvasPaging::inputCell(*hovered,p);
            inside=index>=0&&index==Canvas::EditorCanvasPaging::inputCount(*hovered);
        }
        hovered->setProperty("image_drop_hover",inside?"1":"0");setProperty("imageSourceHoverNode",QVariant::fromValue<qulonglong>(hovered->getId()));update();
    }
    if(hovered&&hovered->getKind()==Canvas::NodeKind::Note){
        const bool refs=Core::Text::NoteNodeState::fromNode(*hovered).activeTab=="reference";
        hovered->setProperty("image_drop_hover",refs?"1":"0");setProperty("imageSourceHoverNode",QVariant::fromValue<qulonglong>(hovered->getId()));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hovered->getId());update();
    }
    if(mode==0||m_scene.hitTest(world.x,world.y)) {
        if(picker)picker->hide();StyledTooltip::hideCanvasTooltip();return;
    }
    if(mode==2&&shift) {
        StyledTooltip::hideCanvasTooltip();
        if(!picker) {
            picker=new LiveImageDropMenu(this);applyGlassSurface(picker,10);
            picker->left=[this]{stopImageDropHover();};
            picker->dropped=[this](QDropEvent* original,Canvas::NodeKind kind,QPoint anchor,bool setDefault){
                if(setDefault)emit statusMessageChanged(I18n::text("Default node for image drops updated"));
                setProperty("imageDropPickedKind",int(kind));
                QDropEvent forwarded(QPointF(anchor),Qt::CopyAction,original->mimeData(),original->buttons(),original->modifiers());
                dropEvent(&forwarded);acceptImageDrop(original);
            };
        }
        if(!picker->isVisible()) {
            picker->dropAnchor=position;
            picker->move(std::clamp(position.x()-110,0,std::max(0,width()-picker->width())),std::clamp(position.y()-18,0,std::max(0,height()-picker->height())));
            picker->show();picker->raise();
        }
    } else {
        if(picker)picker->hide();
        if(!shift)StyledTooltip::showTooltip(I18n::text("Hold Shift to open the node menu"),mapToGlobal(QPoint(width()/2,70)),TooltipPlacement::Bottom);
        else StyledTooltip::hideCanvasTooltip();
    }
}

void CanvasWidget::dropEvent(QDropEvent *event) {
    if (event->mimeData() && event->mimeData()->hasFormat(kCatalogSpawnMime)) {
        event->setDropAction(Qt::CopyAction);event->accept();
        emit catalogItemsDropped(event->mimeData()->data(kCatalogSpawnMime),event->position());
        return;
    }
    const int pickedKind=property("imageDropPickedKind").isValid()?property("imageDropPickedKind").toInt():-1;
    setProperty("imageDropPickedKind",QVariant());
    stopImageDropHover();
    const QMimeData *mimeData = event->mimeData();
    if (!mimeData) return;
    const auto glb = droppedGlb(mimeData);
    if (!glb.isEmpty()) {
        const auto world = m_camera.screenToWorld(float(event->position().x()),float(event->position().y()),
                                                  float(width()),float(height()));
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(world.x,world.y));
        const bool create = !node || node->getKind() != Canvas::NodeKind::ThreeDViewer;
        if (create) node = Canvas::NodeFactory::createThreeDViewerNode(m_scene.generateId(),world.x,world.y);
        node->setProperty("threed_model_url",glb.toStdString());
        node->setProperty("threed_file_name",QFileInfo(glb).fileName().toStdString());
        if (create) {
            m_scene.clearSelection();
            node->setSelected(true);
            m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(
                &m_scene,std::vector<std::shared_ptr<Canvas::CanvasEntity>>{node}));
        }
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        acceptImageDrop(event);
        update();
        return;
    }

    QStringList files;
    if (mimeData->hasUrls()) {
        for (const QUrl &url : mimeData->urls()) {
            QString localFile = url.toLocalFile();
            QFileInfo fi(localFile);
            if (url.isLocalFile() && fi.isFile() && (QImageReader(localFile).canRead()||Services::MediaFiles::supported(localFile))) {
                files.append(localFile);
            }
        }
    } else if (mimeData->hasText()) {
        QString txt = mimeData->text().trimmed();
        if (txt.startsWith("file:///", Qt::CaseInsensitive)) {
            txt = QUrl(txt).toLocalFile();
        }
        if (QFile::exists(txt)) {
            QFileInfo fi(txt);
            if (fi.isFile() && (QImageReader(txt).canRead()||Services::MediaFiles::supported(txt))) {
                files.append(txt);
            }
        }
    }

    // Plain text (Clipboard HUB rows, text editors) becomes a Text tool frame at the drop point.
    // Clipboard HUB also attaches the text as a .txt / .url file for Explorer; those files do not count as media.
    const auto onlyTextFiles=[mimeData]{
        for(const auto& url:mimeData->urls()) {
            const auto suffix=QFileInfo(url.toLocalFile()).suffix().toLower();
            if(!url.isLocalFile()||(suffix!="txt"&&suffix!="md"&&suffix!="url"))return false;
        }
        if(mimeData->hasUrls())return true;
        // A bare web link from elsewhere may point at an image: ImageDrop below still tries to fetch it.
        const auto trimmed=mimeData->text().trimmed();
        const bool link=!trimmed.contains(QRegularExpression("\\s"))&&(trimmed.startsWith("http://",Qt::CaseInsensitive)||trimmed.startsWith("https://",Qt::CaseInsensitive));
        return !mimeData->hasHtml()&&!link;
    };
    // Not inside a node's own window: the frame would land in the node's hidden world column.
    if(files.isEmpty()&&!m_hostScopeId&&mimeData->hasText()&&!mimeData->hasImage()&&!mimeData->text().trimmed().isEmpty()&&onlyTextFiles()) {
        const auto text=mimeData->text();
        const auto lines=text.split('\n');int longest=0;for(const auto& line:lines)longest=std::max(longest,int(line.size()));
        const float frameWidth=std::clamp(float(longest)*8.5f+24.f,280.f,640.f);
        const float frameHeight=std::clamp(float(lines.size())*22.f+24.f,140.f,800.f);
        const auto at=m_camera.screenToWorld(float(event->position().x()),float(event->position().y()),float(width()),float(height()));
        createTextFrame(text,Canvas::Rect{at.x,at.y,frameWidth,frameHeight});
        event->setDropAction(Qt::CopyAction);event->accept();
        return;
    }

    if(files.isEmpty()) {
        const auto dropWorld=m_camera.screenToWorld(float(event->position().x()),float(event->position().y()),float(width()),float(height()));
        const auto document=m_documentId;
        const auto modifiers=event->modifiers();
        const bool accepted=Services::ImageDrop::materialize(*mimeData,this,[this,dropWorld,document,modifiers,pickedKind](const QStringList& paths) {
            if(m_documentId!=document) {emit statusMessageChanged("Импорт отменён: активный холст изменился");return;}
            QMimeData local;QList<QUrl> urls;for(const auto& path:paths)urls.append(QUrl::fromLocalFile(path));local.setUrls(urls);
            const auto screen=m_camera.worldToScreen(dropWorld.x,dropWorld.y,float(width()),float(height()));
            if(pickedKind>=0)setProperty("imageDropPickedKind",pickedKind);
            QDropEvent localDrop(QPointF(screen.x,screen.y),Qt::CopyAction,&local,Qt::LeftButton,modifiers);dropEvent(&localDrop);
        },[this](const QString& message){emit statusMessageChanged(message);});
        if(accepted)acceptImageDrop(event);
        else emit statusMessageChanged("Источник не передал доступные данные изображения или ссылку на файл");
        return;
    }

    if (!files.isEmpty()) {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        Canvas::Point2D dropWorld = m_camera.screenToWorld(static_cast<float>(event->position().x()),
                                                           static_cast<float>(event->position().y()), w, h);

        if(pickedKind>=0) {createDroppedImageNodes(files,dropWorld,static_cast<Canvas::NodeKind>(pickedKind));acceptImageDrop(event);return;}
        auto hitEnt = m_scene.hitTest(dropWorld.x, dropWorld.y);
        auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEnt);
        if(!hitEnt) {
            // An .ico dropped on free canvas opens an Icon Converter with its frames loaded.
            float offset=0;
            for(const auto& file:QStringList(files)) {
                if(!file.endsWith(".ico",Qt::CaseInsensitive))continue;
                auto converter=Canvas::NodeFactory::createIconConverterNode(m_scene.generateId(),dropWorld.x-320.0f+offset,dropWorld.y-40.0f+offset);
                loadIcoIntoNode(converter,file);
                converter->setSelected(true);
                m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene,std::vector<std::shared_ptr<Canvas::CanvasEntity>>{converter}));
                files.removeAll(file);offset+=40.0f;
            }
            if(files.isEmpty()){update();acceptImageDrop(event);return;}
        }
        if(!hitEnt&&(event->modifiers()&Qt::ShiftModifier)&&QSettings("PromptModifier2","PromptModifierApp").value("interface/image_drop_menu",1).toInt()>0) {
            const auto document=m_documentId;
            // Return to the external drag source before entering a popup's modal loop.
            QTimer::singleShot(0,this,[this,document,files,dropWorld]{if(m_documentId==document)showImageDropMenu(files,dropWorld);});
            acceptImageDrop(event);return;
        }

        QStringList mediaFiles,images;for(const auto& file:files)(Services::MediaFiles::supported(file)?mediaFiles:images)<<file;
        if(!mediaFiles.isEmpty()) {
            if(hitNode&&(hitNode->getKind()==Canvas::NodeKind::MediaViewer||hitNode->getKind()==Canvas::NodeKind::DataReader))appendMediaFiles(hitNode,mediaFiles);
            else {auto media=Canvas::NodeFactory::createMediaViewerNode(m_scene.generateId(),dropWorld.x,dropWorld.y);Services::MediaFiles::save(*media,mediaFiles);media->setSelected(true);m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene,std::vector<std::shared_ptr<Canvas::CanvasEntity>>{media}));}
            if(!images.isEmpty())importImageFiles(images,{dropWorld.x+640,dropWorld.y});update();acceptImageDrop(event);return;
        }
        if(hitNode&&hitNode->getKind()==Canvas::NodeKind::Note) {
            const auto payload=QJsonDocument::fromJson(mimeData->data("application/x-promptmodifier-note-reference")).object();
            if(event->source()==this&&payload["document"].toString()==m_documentId&&payload["node"].toString()==QString::number(hitNode->getId())) {
                finishInNodeTextEdit();auto state=Core::Text::NoteNodeState::fromNode(*hitNode);
                auto source=std::find_if(state.references.begin(),state.references.end(),[&](const auto& item){return QString::fromStdString(item.id)==payload["reference"].toString();});
                if(source!=state.references.end()) {
                    const Canvas::NoteLayout l(*hitNode,state);const QPointF point(dropWorld.x-hitNode->getBounds().x,dropWorld.y-hitNode->getBounds().y);
                    int target=int(state.references.size())-1;
                    for(int i=l.offset;i<l.count&&i<l.offset+l.capacity();++i)if(l.card(i).contains(point)){target=i;break;}
                    const auto item=*source;state.references.erase(source);state.references.insert(state.references.begin()+std::clamp(target,0,int(state.references.size())),item);
                    state.saveToNode(*hitNode);syncNoteImageConnections(hitNode);m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();
                }
                event->setDropAction(Qt::MoveAction);event->accept();return;
            }
            appendNoteImages(hitNode,files);event->setDropAction(Qt::CopyAction);event->accept();return;
        }

        if (hitNode && hitNode->getKind()==Canvas::NodeKind::ImageInput) {
            appendImageInputFiles(hitNode,files);
            acceptImageDrop(event);return;
        }
        if (hitNode && hitNode->getKind()==Canvas::NodeKind::PromptProcessor) {
            const Canvas::PromptProcessorLayout l(*hitNode);
            if(l.multiview&&l.imagePanel().contains(QPointF(dropWorld.x-hitNode->getBounds().x,dropWorld.y-hitNode->getBounds().y))) {
                setPromptProcessorImage(hitNode,files.first().toStdString());
                emit statusMessageChanged("Image dropped successfully");
                acceptImageDrop(event);return;
            }
        }
        if (hitNode && hitNode->getKind()==Canvas::NodeKind::IconConverter) {
            dropIconConverterFiles(hitNode,files,QPointF(dropWorld.x-hitNode->getBounds().x,dropWorld.y-hitNode->getBounds().y));
            acceptImageDrop(event);return;
        }
        if (hitNode) {
            QString firstFile = files.first();
            std::string pathStd = firstFile.toStdString();

            if (hitNode->getKind() == Canvas::NodeKind::ImageViewer ||
                hitNode->getKind() == Canvas::NodeKind::ImageInput ||
                hitNode->getKind() == Canvas::NodeKind::ImageAnalyzer) {
                hitNode->setImagePathA(pathStd);
                if (hitNode->getKind() == Canvas::NodeKind::ImageAnalyzer) {
                    auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*hitNode);
                    state.imagePath = pathStd;
                    state.saveToNode(*hitNode);
                }
                hitNode->setTitle(QFileInfo(firstFile).fileName().toStdString());
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                m_imageLoader.queueLoad(hitNode->getId(), pathStd, true);
                emit statusMessageChanged(
                    QString("Assigned image to %1").arg(QString::fromStdString(hitNode->getTitle())));
                update();
                acceptImageDrop(event);
                return;
            } else if (hitNode->getKind() == Canvas::NodeKind::ImageEditor) {
                if (hitNode->isGenerating()) {
                    event->ignore();
                    return;
                }
                const QPointF local(dropWorld.x - hitNode->getBounds().x,
                                    dropWorld.y - hitNode->getBounds().y);
                if(!Canvas::ImageEditorLayout(*hitNode).inputViewport().contains(local)){event->ignore();return;}
                std::vector<std::string> addedPaths;for(const auto& file:files)addedPaths.push_back(file.toStdString());
                Canvas::ImageInputSources::append(*hitNode,addedPaths,Canvas::EditorCanvasPaging::sourceB(*hitNode));
                const int added=int(addedPaths.size());
                update();
                emit statusMessageChanged(
                    QString("Loaded %1 images into source %2")
                        .arg(added)
                        .arg(Canvas::EditorCanvasPaging::sourceB(*hitNode) ? "B" : "A"));
                acceptImageDrop(event);
                return;
            } else if (hitNode->getKind() == Canvas::NodeKind::ImageOutput) {
                hitNode->setImagePathA(pathStd);
                hitNode->setOutputImagePath(pathStd);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                m_imageLoader.queueLoad(hitNode->getId(), pathStd, true);
                emit statusMessageChanged("Assigned image to Image Output node");
                update();
                acceptImageDrop(event);
                return;
            } else if (hitNode->getKind() == Canvas::NodeKind::ThreeDGenerator) {
                // Dropped on a view: that view; elsewhere: the first empty view of the mode.
                const Canvas::ThreeDGeneratorLayout layout(*hitNode, false);
                const QPointF local(dropWorld.x - hitNode->getBounds().x, dropWorld.y - hitNode->getBounds().y);
                int slot = -1;
                for (int i = 0; i < layout.slotCount() && slot < 0; ++i)
                    if (layout.slot(i).contains(local)) slot = i;
                for (int i = 0; i < layout.slotCount() && slot < 0; ++i)
                    if (layout.images[size_t(i)].empty()) slot = i;
                hitNode->setProperty("threed_tab", "preview3d");
                if (layout.textMode) hitNode->setProperty("threed_mode", "image_to_3d"); // a dropped image means image input
                setThreeDSlotImage(hitNode, std::max(slot, 0), QString::fromStdString(pathStd));
                emit statusMessageChanged("Assigned image to 3D Generation");
                acceptImageDrop(event);
                return;
            } else if (hitNode->getKind() == Canvas::NodeKind::CharacterCard ||
                       hitNode->getKind() == Canvas::NodeKind::CharacterAnalyzer) {
                hitNode->setImagePathA(pathStd);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                m_imageLoader.queueLoad(hitNode->getId(), pathStd, true);
                emit statusMessageChanged(QString("Assigned reference image to %1")
                                              .arg(QString::fromStdString(hitNode->getTitle())));
                update();
                acceptImageDrop(event);
                return;
            }
        }

        if(!hitEnt) {
            // A plain drop on empty canvas creates the node chosen in Settings (same list as the Shift drop menu).
            createDroppedImageNodes(files,dropWorld,imageDropKinds()[imageDropDefaultIndex()]);
        } else importImageFiles(files, dropWorld);
        acceptImageDrop(event);
    }
}

void CanvasWidget::showImageDropMenu(const QStringList& files,const Canvas::Point2D& position) {
    if(files.isEmpty())return;
    const auto document=m_documentId;
    GlassMenu menu(this);menu.setTitle(I18n::text("Create node from image"));
    const QStringList titles={"Image Viewer","Image Input","AI Image Editor","Note — References","Image without a node","Icon Converter"};
    const IconType icons[]={IconType::Eye,IconType::Image,IconType::CropPen,IconType::Document,IconType::Cube3D,IconType::Grid2x2};
    const int current=imageDropDefaultIndex();
    for(int i=0;i<6;++i) {
        auto* action=menu.addAction(VectorIcons::get(icons[i]),I18n::text(titles[i]));action->setData(int(imageDropKinds()[i]));
        if(i==current)menu.setDefaultAction(action);
    }
    // Child menu: create the node and make it the default of a plain drop (synced with Settings → Default node).
    menu.addSeparator();
    auto* defaults=new GlassMenu(&menu);defaults->setTitle(I18n::text("Set by default"));
    for(int i=0;i<6;++i) {
        auto* action=defaults->addAction(VectorIcons::get(icons[i]),I18n::text(titles[i]));
        action->setData(int(imageDropKinds()[i]));action->setProperty("setDefault",true);
        action->setCheckable(true);action->setChecked(i==current);
    }
    applyGlassSurface(defaults,10);menu.addMenu(defaults);
    applyGlassSurface(&menu,10);
    const auto screen=m_camera.worldToScreen(position.x,position.y,float(width()),float(height()));
    auto* selected=menu.exec(mapToGlobal(QPoint(qRound(screen.x),qRound(screen.y))));
    if(!selected||!selected->data().isValid()||document!=m_documentId)return;
    const auto kind=static_cast<Canvas::NodeKind>(selected->data().toInt());
    if(selected->property("setDefault").toBool()){setImageDropDefault(kind);emit statusMessageChanged(I18n::text("Default node for image drops updated"));}
    createDroppedImageNodes(files,position,kind);
}

void CanvasWidget::createDroppedImageNodes(const QStringList& files,const Canvas::Point2D& position,Canvas::NodeKind kind) {
    if(files.isEmpty())return;
    if(kind==Canvas::NodeKind::ImageViewer){importImageFiles(files,position);return;}
    if(int(kind)==kNodelessImageKind){importImagesAsEntities(files,position);return;}
    finishInNodeTextEdit();
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> entities;
    if(kind==Canvas::NodeKind::ImageEditor) {
        auto node=Canvas::NodeFactory::createImageEditorNode(m_scene.generateId(),position.x,position.y);
        std::vector<std::string> images;
        for(const auto& file:files){if(images.size()>=Canvas::EditorCanvasPaging::limit)break;node->setEditorInputChecked(int(images.size()),true);images.push_back(file.toStdString());}
        node->setEditorInputImages(images);node->setImagePathA(images.front());node->setSelected(true);entities.push_back(node);
    } else if(kind==Canvas::NodeKind::Note) {
        auto node=Canvas::NodeFactory::createNoteNode(m_scene.generateId(),position.x,position.y,"");
        auto state=Core::Text::NoteNodeState::fromNode(*node);state.activeTab="reference";
        for(const auto& file:files)state.references.push_back({QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString(),file.toStdString(),{}});
        state.saveToNode(*node);node->setSelected(true);entities.push_back(node);
    } else if(kind==Canvas::NodeKind::IconConverter) {
        auto node=Canvas::NodeFactory::createIconConverterNode(m_scene.generateId(),position.x-320.0f,position.y-40.0f);
        node->setSelected(true);entities.push_back(node);
    } else if(kind==Canvas::NodeKind::ImageInput) {
        auto node=Canvas::NodeFactory::createImageInputNode(m_scene.generateId(),position.x,position.y,files.first().toStdString());
        std::vector<std::string> paths;for(const auto& file:files)paths.push_back(file.toStdString());
        node->setBatchFiles(paths);node->setSelectedBatchIndex(0);node->setSelected(true);entities.push_back(node);
    }
    if(entities.empty())return;
    m_scene.clearSelection();
    // Populate first, so undo/redo restores both the node and its imported images.
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene,entities));
    if(kind==Canvas::NodeKind::IconConverter)
        if(auto converter=std::dynamic_pointer_cast<Canvas::NodeEntity>(entities.front()))dropIconConverterFiles(converter,files,QPointF(-1,-1));
    Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);update();
}

void CanvasWidget::importImageFiles(const QStringList &filePaths, const Canvas::Point2D &centerWorldPos) {
    if (filePaths.isEmpty())
        return;

    int count = filePaths.size();
    int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
    float defaultW = 320.0f;
    float defaultH = 260.0f;
    float spacing = 30.0f;

    float gridTotalW = cols * defaultW + (cols - 1) * spacing;
    int rows = (count + cols - 1) / cols;
    float gridTotalH = rows * defaultH + (rows - 1) * spacing;

    float startX = centerWorldPos.x - gridTotalW * 0.5f;
    float startY = centerWorldPos.y - gridTotalH * 0.5f;

    std::vector<std::shared_ptr<Canvas::CanvasEntity>> newEntities;
    newEntities.reserve(count);

    m_scene.clearSelection();

    for (int i = 0; i < count; ++i) {
        int r = i / cols;
        int c = i % cols;
        float x = startX + c * (defaultW + spacing);
        float y = startY + r * (defaultH + spacing);

        Canvas::EntityId id = m_scene.generateId();
        std::string pathStd = filePaths[i].toStdString();

        auto node = Canvas::NodeFactory::createImageViewerNode(id, x, y, pathStd);
        node->setHeaderHidden(count>=2);
        node->setSelected(true);

        // Image Viewer requests its visible display LOD from the shared loader.
        // Do not decode/upload an additional path-keyed texture unused by its renderer.

        newEntities.push_back(node);
    }

    if (!newEntities.empty()) {
        m_commandHistory.executeCommand(
            std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(newEntities)));
        Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
        emit statusMessageChanged(QString("Imported %1 image(s) as Image Viewer node(s)").arg(count));
    }

    update();
}

void CanvasWidget::importImagesAsEntities(const QStringList &filePaths, const Canvas::Point2D &centerWorldPos) {
    if (filePaths.isEmpty())
        return;
    const int count = filePaths.size();
    const int cols = int(std::ceil(std::sqrt(double(count))));
    const float width = 320.f, spacing = 30.f;
    struct Item { QString path; QSize size; float height; };
    std::vector<Item> items;
    for (const auto &path : filePaths) {
        QSize size = QImageReader(path).size();
        if (!size.isValid())
            size = {4, 3};
        items.push_back({path, size, width * float(size.height()) / float(std::max(1, size.width()))});
    }
    const int rows = (count + cols - 1) / cols;
    std::vector<float> rowHeight(rows, 0.f);
    for (int i = 0; i < count; ++i)
        rowHeight[i / cols] = std::max(rowHeight[i / cols], items[i].height);
    float totalH = spacing * float(rows - 1);
    for (float h : rowHeight)
        totalH += h;
    const float totalW = float(cols) * width + spacing * float(cols - 1);
    float y = centerWorldPos.y - totalH * .5f;
    m_scene.clearSelection();
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> entities;
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols && r * cols + c < count; ++c) {
            const auto &item = items[r * cols + c];
            auto entity = std::make_shared<Canvas::ImageEntity>(
                m_scene.generateId(), item.path.toStdString(),
                Canvas::Rect{centerWorldPos.x - totalW * .5f + float(c) * (width + spacing), y, width, item.height},
                item.size.width(), item.size.height());
            entity->setTitle(QFileInfo(item.path).fileName().toStdString());
            entity->setSelected(true);
            entities.push_back(entity);
        }
        y += rowHeight[r] + spacing;
    }
    std::vector<std::pair<Canvas::EntityId, std::string>> loads;
    for (const auto &entity : entities)
        loads.emplace_back(entity->getId(), std::static_pointer_cast<Canvas::ImageEntity>(entity)->getFilePath());
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(entities)));
    for (const auto &[id, path] : loads)
        m_imageLoader.queueLoad(id, path, true);
    Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
    emit statusMessageChanged(QString("Placed %1 image(s) on the canvas without nodes").arg(count));
    update();
}

void CanvasWidget::exportCanvasToImage(const QString &filePath) {
    Canvas::Rect b = m_scene.computeTotalBounds();
    if (b.width <= 10.0f || b.height <= 10.0f) {
        emit statusMessageChanged("Canvas is empty. Nothing to export.");
        return;
    }

    b.x -= 40.0f;
    b.y -= 40.0f;
    b.width += 80.0f;
    b.height += 80.0f;

    float maxDim = 4096.0f;
    float scale = 1.0f;
    if (b.width > maxDim || b.height > maxDim) {
        scale = maxDim / std::max(b.width, b.height);
    }

    int imgW = static_cast<int>(b.width * scale);
    int imgH = static_cast<int>(b.height * scale);

    QImage exportImg(imgW, imgH, QImage::Format_ARGB32_Premultiplied);
    exportImg.fill(QColor(20, 22, 26));

    QPainter p(&exportImg);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.scale(scale, scale);
    p.translate(-b.x, -b.y);

    // Draw background grid
    p.setPen(QPen(QColor(35, 40, 50), 1.0));
    for (float x = std::floor(b.x / 50.0f) * 50.0f; x < b.x + b.width; x += 50.0f) {
        p.drawLine(QPointF(x, b.y), QPointF(x, b.y + b.height));
    }
    for (float y = std::floor(b.y / 50.0f) * 50.0f; y < b.y + b.height; y += 50.0f) {
        p.drawLine(QPointF(b.x, y), QPointF(b.x + b.width, y));
    }

    // Draw connection spline wires
    for (const auto &[cid, conn] : m_scene.getAllConnections()) {
        auto fromEntity = m_scene.getEntity(conn->getFromNodeId());
        auto toEntity = m_scene.getEntity(conn->getToNodeId());
        auto fromNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(fromEntity);
        auto toNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(toEntity);
        if (fromNode && toNode) {
            Canvas::Point2D p0 = fromNode->getPortWorldPosition(conn->getFromPortId());
            Canvas::Point2D p3 = toNode->getPortWorldPosition(conn->getToPortId());
            float dist = std::abs(p3.x - p0.x) * 0.5f;
            QPainterPath path;
            path.moveTo(p0.x, p0.y);
            if(m_wireStyle==2)path.lineTo(p3.x,p3.y);
            else path.cubicTo(p0.x + dist, p0.y, p3.x - dist, p3.y, p3.x, p3.y);
            p.setPen(QPen(QColor(0, 180, 255, 200), 3.0));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
    }

    // Draw entities
    for (const auto &[id, ent] : m_scene.getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            Rendering::NodeUiRenderer uiRenderer;
            QImage nodeImg = uiRenderer.renderNodeImage(*node, false, false);
            p.drawImage(QRectF(node->getBounds().x, node->getBounds().y, node->getBounds().width,
                               node->getBounds().height),
                        nodeImg);
        } else {
            auto img = std::dynamic_pointer_cast<Canvas::ImageEntity>(ent);
            if (img && !img->getFilePath().empty()) {
                QImage imgFile(QString::fromStdString(img->getFilePath()));
                if (!imgFile.isNull()) {
                    p.drawImage(QRectF(img->getBounds().x, img->getBounds().y, img->getBounds().width,
                                       img->getBounds().height),
                                imgFile);
                }
            }
        }
    }

    p.end();

    if (exportImg.save(filePath)) {
        Services::Notifications::fileSaved(filePath, "Изображение холста сохранено");
        emit statusMessageChanged("Exported canvas image to: " + filePath);
    } else {
        emit statusMessageChanged("Failed to export canvas image.");
    }
}

} // namespace UI
