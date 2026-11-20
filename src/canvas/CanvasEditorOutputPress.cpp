#include "ImageEditorLayout.h"
#include "EditorSelection.h"
#include <QVariantAnimation>
#include <QLineEdit>
#include <QIntValidator>
#include "CanvasWidgetSupport.h"
#include "rendering/ToggleAnimationManager.h"
#include "../app/PromptLibraryPanel.h"
#include "../app/DictationDialog.h"

namespace UI {
namespace {
class EditorRangeInput final : public QLineEdit {
public:
    EditorRangeInput(const QString &text, QWidget *owner) : QLineEdit(text, owner) {
        // A separate tool window never paints into the Direct3D canvas surface.
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint);
        qApp->installEventFilter(this);
    }
protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (isVisible() && event->type() == QEvent::MouseButtonPress) {
            const auto *widget = qobject_cast<QWidget *>(watched);
            if (widget != this && (!widget || !isAncestorOf(widget)))
                emit editingFinished();
        }
        if (watched == this && isVisible() && event->type() == QEvent::WindowDeactivate)
            emit editingFinished();
        return QLineEdit::eventFilter(watched, event);
    }
    void focusOutEvent(QFocusEvent *event) override {
        const bool invalid = !hasAcceptableInput();
        QLineEdit::focusOutEvent(event);
        // QLineEdit suppresses editingFinished for an empty/invalid number.
        // Still dismiss the overlay and keep the previous range value.
        if (invalid) emit editingFinished();
    }
};
}

bool CanvasWidget::handleEditorOutputPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                           float localY, QMouseEvent *event,
                                           const Canvas::Point2D &worldPos) {
    const Canvas::ImageEditorLayout layout(*hitNode);
    for(int i=0;i<2;++i)if(layout.previewSizeButton(true,i).contains(QPointF(localX,localY))) {
        if(!hitNode->isSequenceMode())hitNode->setProperty(Canvas::GalleryPreviewSize::key(true),std::to_string(std::min(128,Canvas::GalleryPreviewSize::get(*hitNode,true,128))));
        Canvas::GalleryPreviewSize::change(*hitNode,true,128,i?1:-1);
        if(!hitNode->isSequenceMode())hitNode->setProperty(Canvas::GalleryPreviewSize::key(true),std::to_string(std::min(128,Canvas::GalleryPreviewSize::get(*hitNode,true,128))));
        hitNode->setProperty("editor_output_page","0");
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();return true;
    }
    if(!layout.historyViewport().isEmpty() && layout.historyViewport().contains(QPointF(localX,localY))) {
        if(layout.historyToggle().contains(QPointF(localX,localY))){toggleEditorHistory(hitNode);return true;}
        if(layout.historyCapacity()==0)return true; // collapsed bar: nothing else is clickable
    }
    if(layout.historyCapacity()>0 && layout.historyViewport().contains(QPointF(localX,localY))) {
        const QPointF local(localX,localY);
        m_dragImageCandidateNodeId=0; // only a press on a history thumbnail starts an image drag (set below)
        const auto history=hitNode->getEditorHistory();
        const auto finish=[&] {
            hitNode->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();
        };
        const auto toFrames=[&](const std::vector<std::string>& paths) {
            QVector<Services::ExportFrame> frames;int n=1;
            for(const auto& path:paths)if(QFile::exists(QString::fromStdString(path)))frames.push_back({n++,QString::fromStdString(path),{}});
            return frames;
        };
        for(int b=0;b<Canvas::ImageEditorLayout::kHistoryButtons;++b) {
            if(!layout.historyButton(b).contains(local))continue;
            const auto selected=hitNode->getEditorHistorySelected();
            switch(b) {
            case 0:hitNode->setEditorHistorySelection(history);break;
            case 1:hitNode->setEditorHistorySelection({});break;
            case 2:{std::vector<std::string> inverted;for(const auto& path:history)if(!hitNode->isEditorHistoryChecked(path))inverted.push_back(path);hitNode->setEditorHistorySelection(inverted);break;}
            case 3:case 4:{
                const auto frames=toFrames(selected);
                if(frames.isEmpty()){emit statusMessageChanged("Нет выделенных изображений в истории");break;}
                if(b==3) {
                    const auto directory=Services::StoragePaths::directory(Services::StoragePaths::Category::Images);
                    if(directory.isEmpty())break;
                    const auto result=Services::exportFramesFolder(frames,directory);
                    emit statusMessageChanged(result.error.isEmpty()?QString("Exported %1 images to %2").arg(result.count).arg(directory):result.error);
                } else {
                    const auto destination=Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip,QString("history_%1.zip").arg(hitNode->getId()));
                    if(destination.isEmpty())break;
                    const auto result=Services::exportFramesZip(frames,destination,"history");
                    emit statusMessageChanged(result.error.isEmpty()?QString("Exported %1 images to ZIP: %2").arg(result.count).arg(destination):result.error);
                }
                break;
            }
            case 5:{
                if(selected.empty()){emit statusMessageChanged("Нет выделенных изображений в истории");break;}
                const Canvas::EntityId noteId=m_scene.generateId();const auto nb=hitNode->getBounds();
                auto note=Canvas::NodeFactory::createNoteNode(noteId,nb.x+nb.width+40.f,nb.y);
                Core::Text::NoteNodeState state;
                state.text=QString("References from %1 (History)").arg(QString::fromStdString(hitNode->getTitle())).toStdString();
                state.activeTab="reference";int index=1;
                for(const auto& path:selected) {
                    if(!QFile::exists(QString::fromStdString(path)))continue;
                    Core::Text::NoteReferenceItem item;item.id=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
                    item.image=path;item.caption=QString("History #%1").arg(index++).toStdString();state.references.push_back(item);
                }
                // Added through the command history like other spawned nodes: the scene then tracks its selection
                // and spatial index, so the note can be dragged and deselected (a raw addEntity left it stuck).
                state.saveToNode(*note);m_scene.clearSelection();note->setSelected(true);
                m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene,std::vector<std::shared_ptr<Canvas::CanvasEntity>>{note}));
                m_imageRenderer->getNodeUiRenderer().invalidateNode(noteId);
                emit statusMessageChanged(QString("Created Note node with %1 history references").arg(state.references.size()));
                break;
            }
            case 6:sendHistoryToImageInput(hitNode,selected);break;
            case 7:hitNode->removeEditorHistory(history);hitNode->setProperty("editor_history_scroll","0");break;
            case 8:case 9:Canvas::GalleryPreviewSize::changeKey(*hitNode,Canvas::GalleryPreviewSize::historyKey(),128,b==9?1:-1);hitNode->setProperty("editor_history_scroll","0");break;
            case 10:{ // selected history images onto the canvas as nodeless images, right of the node
                QStringList files;
                for(const auto& path:selected)if(QFile::exists(QString::fromStdString(path)))files<<QString::fromStdString(path);
                if(files.isEmpty()){emit statusMessageChanged("Нет выделенных изображений в истории");break;}
                const auto nb=hitNode->getBounds();
                importImagesAsEntities(files,{nb.x+nb.width+60.f+320.f,nb.y+320.f});
                emit statusMessageChanged(QString("Placed %1 history image(s) on the canvas without a node").arg(files.size()));
                break;
            }
            }
            finish();return true;
        }
        const int first=layout.historyFirst();
        for(int i=0;i<layout.historyVisible();++i) {
            const std::string path=history[history.size()-1-(first+i)];
            if(layout.historyCheckbox(i).adjusted(-2,-2,2,2).contains(local)) {
                auto selected=hitNode->getEditorHistorySelected();
                const auto it=std::find(selected.begin(),selected.end(),path);
                if(it==selected.end())selected.push_back(path);else selected.erase(it);
                hitNode->setEditorHistorySelection(selected);finish();return true;
            }
            for(int k=0;k<3;++k)if(layout.historyCellButton(i,k).contains(local)) {
                if(k==0)hitNode->removeEditorHistory({path});
                else if(k==1) {
                    QImage image(QString::fromStdString(path));
                    if(!image.isNull()){QApplication::clipboard()->setImage(image);emit statusMessageChanged("Image copied to clipboard");}
                } else sendHistoryToImageInput(hitNode,{path});
                finish();return true;
            }
        }
        for(int i=0;i<layout.historyVisible();++i)if(layout.historyCell(i).contains(local)) {
            // A click highlights the frame (Shift extends the range); a double click opens it in the viewer.
            const auto &path=history[history.size()-1-(first+i)];
            Canvas::EditorSelection::selectHistory(*hitNode,history,path,event->modifiers()&Qt::ShiftModifier);
            // Dragging the thumbnail out takes this history image (not the image selected in the input window).
            if(QFile::exists(QString::fromStdString(path))) {
                hitNode->setProperty("editor_drag_source","history");
                hitNode->setProperty("editor_drag_history_path",path);
                m_dragImageStartPos=event->pos();
                m_dragImageCandidateNodeId=hitNode->getId();
            }
            finish();return true;
        }        return true; // clicks on the history window never fall through to the output cards
    }    const float rightX = layout.rightX, rightW = layout.rightW, contentY = layout.contentY;
    // ==========================================
    // 2. RIGHT PANE INTERACTIONS
    // ==========================================
    if (localX >= rightX && localX <= rightX + rightW) {
        const QPointF local(localX,localY);
        const auto invalidate=[&] {
            hitNode->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();
        };
        if(layout.clearOutputs().contains(local)) {
            hitNode->clearEditorOutputImages();hitNode->setOutputImagePath("");invalidate();return true;
        }
        if(hitNode->isSequenceMode()) {
            if(Canvas::EditorCanvasPaging::previous(rightX+rightW-168,contentY).contains(local)||Canvas::EditorCanvasPaging::next(rightX+rightW-168,contentY).contains(local)) {
                Canvas::EditorCanvasPaging::turn(*hitNode,true,Canvas::EditorCanvasPaging::next(rightX+rightW-168,contentY).contains(local)?1:-1);invalidate();return true;
            }
            const int maximum=std::max(1,Canvas::EditorCanvasPaging::outputCount(*hitNode));
            for(bool end:{false,true}) {
                const int current=end?hitNode->getEditorRangeEnd():hitNode->getEditorRangeStart();
                for(bool increment:{false,true})if(layout.rangeArrow(end,increment).contains(local)) {
                    const int value=std::clamp(current+(increment?1:-1),1,maximum);
                    if(end)hitNode->setEditorRangeEnd(value);else hitNode->setEditorRangeStart(value);
                    hitNode->setProperty("editor_range_manual","1"); // the range stops following the input count
                    invalidate();return true;
                }
                if(layout.rangeField(end).contains(local)) {
                    finishInNodeTextEdit();
                    for (auto *previous : findChildren<QLineEdit *>("editorRangeInput")) {
                        previous->clearFocus();
                        previous->hide();
                        previous->deleteLater();
                    }
                    auto *edit=new EditorRangeInput(QString::number(current),this);
                    edit->setObjectName("editorRangeInput");edit->setAlignment(Qt::AlignCenter);
                    edit->setValidator(new QIntValidator(1,maximum,edit));
                    edit->setStyleSheet("QLineEdit { color: #cbd8e7; background: #0f1520; border: none; border-radius: 3px; padding: 0px; }");
                    const auto rect=layout.rangeField(end);const auto bounds=hitNode->getBounds();
                    const auto screen=m_camera.worldToScreen(bounds.x+float(rect.left()),bounds.y+float(rect.top()),width(),height());
                    const float zoom=m_camera.getZoom();
                    const auto global=mapToGlobal(QPoint(qRound(screen.x),qRound(screen.y)));
                    edit->setGeometry(global.x(),global.y(),std::max(20,qRound(rect.width()*zoom)),std::max(16,qRound(rect.height()*zoom)));
                    auto font=edit->font();font.setPixelSize(std::max(9,qRound(11*zoom)));edit->setFont(font);
                    setProperty("shortcutTextEditing",true);
                    connect(edit,&QLineEdit::editingFinished,this,[this,edit,hitNode,end,maximum] {
                        if(edit->property("committed").toBool())return;
                        edit->setProperty("committed",true);
                        if(m_scene.getEntity(hitNode->getId())==hitNode && edit->hasAcceptableInput()) {
                            const int value=std::clamp(edit->text().toInt(),1,maximum);
                            if(end)hitNode->setEditorRangeEnd(value);else hitNode->setEditorRangeStart(value);
                            hitNode->setProperty("editor_range_manual","1");
                            hitNode->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();
                        }
                        setProperty("shortcutTextEditing",false);edit->hide();edit->deleteLater();update();
                    });
                    edit->show();edit->raise();edit->setFocus();edit->selectAll();return true;
                }
            }
            if(layout.rangeApply().contains(local)) {
                const int first=std::min(hitNode->getEditorRangeStart(),hitNode->getEditorRangeEnd());
                const int last=std::max(hitNode->getEditorRangeStart(),hitNode->getEditorRangeEnd());
                for(int i=0;i<maximum;++i)hitNode->setEditorOutputChecked(i,i+1>=first&&i+1<=last);
                invalidate();return true;
            }
        }
        const float toolY=layout.toolbarY()-2,toolH=28;
        if(localY>=toolY&&localY<=toolY+toolH) {
            int tIdx=-1;for(int i=0;i<8;++i)if(layout.toolbar(i).contains(local))tIdx=i;
            if(tIdx>=0) {
                int totalFrames = Canvas::EditorCanvasPaging::outputCount(*hitNode);
                switch (tIdx) {
                case 0: { // Select all [✓]
                    for (int i = 0; i < totalFrames; ++i)
                        hitNode->setEditorOutputChecked(i, true);
                    emit statusMessageChanged("Selected all output frames");
                    break;
                }
                case 1: { // Deselect all [⊘]
                    for (int i = 0; i < totalFrames; ++i)
                        hitNode->setEditorOutputChecked(i, false);
                    emit statusMessageChanged("Deselected all output frames");
                    break;
                }
                case 2: { // Invert selection [⇄]
                    for (int i = 0; i < totalFrames; ++i)
                        hitNode->setEditorOutputChecked(i, !hitNode->isEditorOutputChecked(i));
                    emit statusMessageChanged("Inverted frame selection");
                    break;
                }
                case 3: { // Run Selected [▶]
                    generateImageEditorForNode(hitNode);
                    return true;
                }
                case 4: { // Download Selected [⬇]
                    exportEditorImages(hitNode, false);
                    break;
                }
                case 5: { // Export Selected as ZIP [📦]
                    exportEditorImagesZip(hitNode, false);
                    break;
                }
                case 6: { // Send Outputs to Note [📝]
                    sendEditorOutputsToNote(hitNode);
                    break;
                }
                case 7: { // Sync Prompts and Images / Refresh [🔄]
                    syncEditorPrompts(hitNode);
                    syncEditorImages(hitNode);
                    break;
                }
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
        }

        const float botCtrlY = layout.controlsY;

        // (D) Output Cards Grid (6x2)
        float outGridY = float(layout.outputCard(0).y());
        float outGridH = float(layout.outputViewport().bottom()) - outGridY - 6.0f;
        int outCols = layout.galleryColumns(true);
        int outRows = layout.galleryRows(true);
        float outGap = layout.galleryGap();
        float cardW = float(layout.outputCard(0).width());
        float cardH = float(layout.outputCard(0).height());
        int totalFrames = Canvas::EditorCanvasPaging::outputCount(*hitNode);

        if (localY >= outGridY && localY <= outGridY + outGridH) {
            int c = std::clamp(static_cast<int>((localX - float(layout.outputCard(0).x())) / (cardW + outGap)), 0, outCols - 1);
            int r = std::clamp(static_cast<int>((localY - outGridY) / (cardH + outGap)), 0, outRows - 1);
            int cardIdx = Canvas::EditorCanvasPaging::index(*hitNode, true, r * outCols + c);
            if (!layout.outputCard(r*outCols+c).contains(QPointF(localX,localY)))return true;
            if (cardIdx < totalFrames) {
                float cx = float(layout.outputCard(0).x()) + c * (cardW + outGap);
                float cy = outGridY + r * (cardH + outGap);

                // Checkbox click top-left (18x18)
                if (hitNode->isSequenceMode()&&localX <= cx + 20.0f && localY <= cy + 20.0f) {
                    hitNode->setEditorOutputChecked(cardIdx, !hitNode->isEditorOutputChecked(cardIdx));
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    return true;
                }

                // Card body click: select card and prepare drag or view
                hitNode->setEditorSelectedOutputIndex(cardIdx);
                Canvas::EditorSelection::select(*hitNode,1,cardIdx,event->modifiers()&Qt::ShiftModifier);
                hitNode->setProperty("editor_drag_source", "output");
                const auto &outs = hitNode->getEditorOutputImages();
                std::string cardImg = (cardIdx < static_cast<int>(outs.size())) ? outs[cardIdx] : "";
                if (cardImg.empty() && cardIdx == 0)
                    cardImg = hitNode->getOutputImagePath();

                if (!cardImg.empty() && QFile::exists(QString::fromStdString(cardImg))) {
                    m_dragImageStartPos = event->pos();
                    m_dragImageCandidateNodeId = hitNode->getId();
                    if(!hitNode->isSequenceMode())setProperty("editorInputPreviewPath",QString::fromStdString(cardImg));
                    emit statusMessageChanged(QString("Selected output frame #%1").arg(cardIdx + 1));
                } else {
                    emit statusMessageChanged(
                        QString("Selected empty frame #%1; use Run to generate selected frames.")
                            .arg(cardIdx + 1));
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
        }
    }

    return false;
}

void CanvasWidget::toggleEditorHistory(const std::shared_ptr<Canvas::NodeEntity> &node) {
    const bool hide=node->getProperty("editor_history_hidden","0")!="1";
    node->setProperty("editor_history_hidden",hide?"1":"0");
    const double from=std::atof(node->getProperty("editor_history_t","1").c_str());
    const double fadeFrom=(!hide&&from<0.01)?0.0:std::atof(node->getProperty("editor_history_f","1").c_str()); // a collapsed panel always re-opens with hidden content
    const QString name=QString("editorHistoryAnim%1").arg(node->getId());
    for(auto* old:findChildren<QVariantAnimation*>(name)){old->stop();old->deleteLater();}
    // Two stages. Hide: fade buttons and thumbnails, then slide the panel down. Show: slide up, then fade the content in.
    auto* animation=new QVariantAnimation(this);
    animation->setObjectName(name);animation->setDuration(420);
    animation->setStartValue(0.0);animation->setEndValue(1.0);
    const auto id=node->getId();
    connect(animation,&QVariantAnimation::valueChanged,this,[this,id,hide,from,fadeFrom](const QVariant& value){
        if(auto n=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(id))) {
            const double progress=value.toDouble(),split=0.4;
            double slide,fade;
            if(hide) {
                fade=fadeFrom*(1.0-std::clamp(progress/split,0.0,1.0));
                slide=from*(1.0-QEasingCurve(QEasingCurve::InCubic).valueForProgress(std::clamp((progress-split)/(1.0-split),0.0,1.0)));
            } else {
                const double slidePart=std::clamp(progress/(1.0-split),0.0,1.0);
                slide=from+(1.0-from)*QEasingCurve(QEasingCurve::OutCubic).valueForProgress(slidePart);
                fade=fadeFrom+(1.0-fadeFrom)*std::clamp((progress-(1.0-split))/split,0.0,1.0);
            }
            n->setProperty("editor_history_t",std::to_string(slide));n->setProperty("editor_history_f",std::to_string(fade));
            m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();
        }
    });
    connect(animation,&QVariantAnimation::finished,this,[this,id,hide]{
        if(auto n=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(id))) {
            n->setProperty("editor_history_t",hide?"0":"1");n->setProperty("editor_history_f",hide?"0":"1");n->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();
        }
    });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void CanvasWidget::sendHistoryToImageInput(const std::shared_ptr<Canvas::NodeEntity> &node,const std::vector<std::string> &paths) {
    QStringList files;
    for(const auto& path:paths)if(QFile::exists(QString::fromStdString(path)))files<<QString::fromStdString(path);
    if(files.isEmpty()){emit statusMessageChanged("Нет изображений для отправки в Image Input");return;}
    const auto bounds=node->getBounds();
    auto input=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput,m_scene.generateId(),bounds.x+bounds.width+40.f,bounds.y,"Image Input");
    if(!input)return;
    m_scene.clearSelection();input->setSelected(true);
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene,std::vector<std::shared_ptr<Canvas::CanvasEntity>>{input}));
    appendImageInputFiles(input,files);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(input->getId());update();
    emit statusMessageChanged(QString("Sent %1 image(s) to a new Image Input").arg(files.size()));
}

} // namespace UI











