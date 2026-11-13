#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "ImageViewerLayout.h"
#include "CanvasWidgetSupport.h"
#include <QInputDialog>

namespace UI {

void CanvasWidget::mouseDoubleClickEvent(QMouseEvent *event) {
    if (hostedDoubleClick(event))
        return;
    // A fast second click on the selection panel is another click (undo twice, align again).
    if (selectionPanelPress(event))
        return;
    // Inside a text frame that is being edited a double click selects the word under the cursor.
    if (findChild<QPlainTextEdit *>("TextFrameEditor", Qt::FindDirectChildrenOnly) && textFrameEditPointer(event, 3))
        return;
    // Same for the arrow panel and the image / text-frame button bars: never an edit or viewer double-click.
    if (arrowBarPress(event) || rectangleBarPress(event) || imageBarPress(event)) {
        setProperty("barClickMs", QVariant::fromValue(QDateTime::currentMSecsSinceEpoch()));
        return;
    }
    // The first click hid its bar (close / delete): the second click must not reach what lies under it.
    if (const qint64 last = property("barClickMs").toLongLong();
        last && QDateTime::currentMSecsSinceEpoch() - last <= QApplication::doubleClickInterval()) {
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()),
                                                          static_cast<float>(event->pos().y()), w, h);
        if (groupHeaderDoubleClick(worldPos)) {
            event->accept();
            return;
        }

        auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
        if (hitEntity) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
            if (node) {
                float localX = worldPos.x - node->getBounds().x;
                float localY = worldPos.y - node->getBounds().y;
                float hdrH = node->getHeaderHeight();
                float nw = node->getBounds().width;
                if(!node->isHeaderHidden()&&!Canvas::NodePresentation::simple()&&Canvas::NodeHeaderLayout(nw, node->headerHostControls()).button(10).contains(localX,localY)) {
                    handleNodeHeaderPress(node,localX,localY,event,worldPos);
                    event->accept();return;
                }

                if ((!node->isHeaderHidden() || Canvas::NodePresentation::simple()) && localY <= hdrH) {
                    const Canvas::NodeHeaderLayout headerLayout(nw, node->headerHostControls());

                    const bool hitBtn = headerLayout.hit(localX, localY) >= 0 ||
                                        headerLayout.hitWindowButton(localX, localY) >= 0 ||
                                        (headerLayout.hasStatusPills() &&
                                         (headerLayout.statusPill(0).contains(localX, localY) ||
                                          headerLayout.statusPill(1).contains(localX, localY) ||
                                          headerLayout.statusPill(2).contains(localX, localY)));

                    // Only toggle collapse when double-clicking FREE header space (not buttons)
                    if (!hitBtn) {
                        m_commandHistory.executeCommand(
                            std::make_unique<Commands::CollapseNodeCommand>(&m_scene, node));
                        node->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                        emit statusMessageChanged(node->isCollapsed() ? "Node collapsed" : "Node expanded");
                    }
                    return;
                }

                auto hitField = Canvas::NodeLayout::hitTestTextField(*node, QPointF(localX, localY));
                if (hitField) {
                    if (!m_textController.isActive() || m_textController.getActiveNodeId() != node->getId() ||
                        m_textController.getActiveFieldKey() != hitField->fieldKey) {
                        startInNodeTextEdit(node, hitField->fieldKey, QPointF(localX, localY));
                    }
                    m_textController.handleMouseDoubleClick(QPointF(localX, localY));
                    m_textDoubleClickClock.start();m_textDoubleClickPosition=event->pos();
                    m_textDoubleClickNode=node->getId();m_textDoubleClickField=hitField->fieldKey;
                    return;
                }

                if(Canvas::NodePresentation::simple())return;
                // If double-clicking body controls/switches/buttons -> treat as second click so toggle
                // toggles on then off!
                if (node->getKind() == Canvas::NodeKind::TextInput) {
                    if (handleTextInputBodyPress(node, localX, localY, event, worldPos))
                        return;
                    startInlineTextEdit(node);
                    return;
                } else if (node->getKind() == Canvas::NodeKind::Note) {
                    handleNoteMousePress(node,localX,localY);
                    return;
                } else if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                    {   // Double click on any image tile (input, output, history) opens it in the viewer.
                        const Canvas::ImageEditorLayout layout(*node);const QPointF point(localX,localY);
                        QStringList paths;int index=-1;
                        const auto existing=[](const std::string& path){return !path.empty()&&QFile::exists(QString::fromStdString(path));};
                        if(layout.historyCapacity()>0&&layout.historyViewport().contains(point)) {
                            const auto history=node->getEditorHistory();
                            for(int i=0;i<layout.historyVisible();++i) {
                                const int slot=int(history.size())-1-(layout.historyFirst()+i);
                                if(!layout.historyCell(i).contains(point)||layout.historyCheckbox(i).contains(point))continue;
                                bool onButton=false;for(int k=0;k<3;++k)onButton=onButton||layout.historyCellButton(i,k).contains(point);
                                if(onButton)return;
                                for(auto r=history.rbegin();r!=history.rend();++r)if(existing(*r))paths<<QString::fromStdString(*r);
                                index=paths.indexOf(QString::fromStdString(history[slot]));break;
                            }
                            if(index>=0){auto* viewer=new ImageViewerModal(paths,index,this);viewer->show();viewer->raise();}
                            return;                        }
                        for(int i=0;i<layout.galleryCapacity(true)&&index<0;++i) {
                            const QRectF card=layout.outputCard(i);
                            if(!card.contains(point)||QRectF(card.x(),card.y(),22,22).contains(point))continue; // check box: no viewer
                            const int frame=Canvas::EditorCanvasPaging::index(*node,true,i);
                            const auto &outs=node->getEditorOutputImages();
                            std::string path=frame>=0&&frame<int(outs.size())?outs[frame]:"";
                            if(path.empty()&&frame==0)path=node->getOutputImagePath();
                            if(existing(path)){paths<<QString::fromStdString(path);index=0;}
                        }
                        if(index<0) {
                            const int cell=Canvas::EditorCanvasPaging::inputCell(*node,point);
                            int local=-1;for(int i=0;i<layout.galleryCapacity(false);++i)if(layout.inputCard(i).contains(point))local=i;
                            const QRectF inCard=local>=0?layout.inputCard(local):QRectF();
                            if(cell>=0&&local>=0&&!QRectF(inCard.x(),inCard.y(),22,22).contains(point)&&!layout.inputClose(local).adjusted(-2,-2,2,2).contains(point)) {
                                const auto &inputs=Canvas::EditorCanvasPaging::inputs(*node);
                                const std::string path=cell<int(inputs.size())?inputs[cell]:(cell==0?(Canvas::EditorCanvasPaging::sourceB(*node)?node->getImagePathB():node->getImagePathA()):"");
                                if(existing(path)){paths<<QString::fromStdString(path);index=0;}
                            }
                        }
                        if(index>=0){auto* viewer=new ImageViewerModal(paths,index,this);viewer->show();viewer->raise();return;}
                    }
                    if (handleImageEditorBodyPress(node, localX, localY, event, worldPos))
                        return;
                    if (localX >= 402) {
                        const auto &images = node->getEditorOutputImages();
                        const int frame = node->getEditorSelectedOutputIndex();
                        const auto path =
                            QString::fromStdString(frame >= 0 && frame < int(images.size())
                                                       ? images[frame]
                                                       : (frame == 0 ? node->getOutputImagePath() : ""));
                        if (!path.isEmpty()) {
                            auto *viewer = new ImageViewerModal(path, this);
                            viewer->setAttribute(Qt::WA_DeleteOnClose);
                            viewer->show();
                        }
                    } else if (Canvas::EditorCanvasPaging::inputCell(*node, QPointF(localX, localY)) >= 0) {
                        if (Canvas::EditorCanvasPaging::sourceB(*node)) {
                            const int index =
                                Canvas::EditorCanvasPaging::inputCell(*node, QPointF(localX, localY));
                            const auto &inputs = Canvas::EditorCanvasPaging::inputs(*node);
                            const auto path = QString::fromStdString(
                                index < int(inputs.size()) ? inputs[index]
                                                           : (index == 0 ? node->getImagePathB() : ""));
                            if (!path.isEmpty()) {
                                auto *viewer = new ImageViewerModal(path, this);
                                viewer->setAttribute(Qt::WA_DeleteOnClose);
                                viewer->show();
                            }
                        }
                    }
                    return;
                } else if (node->getKind() == Canvas::NodeKind::ImageInput) {
                    const Canvas::ImageInputLayout l(*node);const QPointF point(localX,localY);
                    const int c=l.controlAt(point,node->getImageInputMode());
                    if(c==Canvas::ImageInputLayout::PreviewPrevious||c==Canvas::ImageInputLayout::PreviewNext){handleImageInputBodyPress(node,localX,localY,event,worldPos);return;}
                    QStringList paths;int index=-1;
                    if(c>=Canvas::ImageInputLayout::ResultActionBase){event->accept();return;}if(c>=Canvas::ImageInputLayout::ResultBase){for(const auto& p:node->getGeneratedSlicePaths())paths<<QString::fromStdString(p);index=l.resultIndex(l.resultOffset+c-Canvas::ImageInputLayout::ResultBase);}
                    else if(c>=Canvas::ImageInputLayout::SourceBase|| (node->getImageInputMode()==0&&l.dropZone().contains(point))){for(const auto& p:node->getBatchFiles())paths<<QString::fromStdString(p);if(paths.isEmpty()&&!node->getImagePathA().empty())paths<<QString::fromStdString(node->getImagePathA());index=c>=Canvas::ImageInputLayout::SourceBase?l.sourceOffset+c-Canvas::ImageInputLayout::SourceBase:node->getSelectedBatchIndex();}
                    if(index>=0&&index<paths.size()){auto* viewer=new ImageViewerModal(paths,index,this);viewer->show();viewer->raise();return;}
                    if (handleImageInputBodyPress(node, localX, localY, event, worldPos))return;
                    if (!node->getImagePathA().empty() &&
                        QFile::exists(QString::fromStdString(node->getImagePathA()))) {
                        openImageViewerForNode(node);
                        return;
                    }
                } else if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                    if (handleImageOutputBodyPress(node, localX, localY, event, worldPos))
                        return;
                } else if(node->getKind()==Canvas::NodeKind::MediaViewer){handleMediaViewerMousePress(node,localX,localY);return;} else if (node->getKind() == Canvas::NodeKind::ImageViewer ||
                           node->getKind() == Canvas::NodeKind::MediaViewer) {
                    if(node->getKind()==Canvas::NodeKind::ImageViewer&&!Canvas::ImageViewerLayout(*node).image.contains(localX,localY))return;
                    if (!node->getImagePathA().empty() &&
                        QFile::exists(QString::fromStdString(node->getImagePathA()))) {
                        openImageViewerForNode(node);
                        return;
                    }
                } else if (node->getKind() == Canvas::NodeKind::ComfyWorkflow) {
                    openComfyWorkflowModalForNode(node);
                    return;
                } else if (node->getKind() == Canvas::NodeKind::ThreeDGenerator) {
                    openThreeDViewerForNode(node);
                    return;
                }
                return;
            }

            auto img = std::dynamic_pointer_cast<Canvas::ImageEntity>(hitEntity);
            if (img && img->isTextFrame()) {
                editTextFrame(img);
                event->accept();
                return;
            }
            if (img && !img->getFilePath().empty()) {
                auto *dlg = new ImageViewerModal(QString::fromStdString(img->getFilePath()), this);
                dlg->show();
                dlg->raise();
                dlg->activateWindow();
                return;
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

} // namespace UI







