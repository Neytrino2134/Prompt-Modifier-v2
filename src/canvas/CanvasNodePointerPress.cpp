#include "ImageOutputLayout.h"
#include "CanvasWidgetSupport.h"
#include "TextFieldScroll.h"
#include "ImageViewerLayout.h"
#include "ImageEditorLayout.h"
#include "IconConverterLayout.h"

namespace UI {

bool CanvasWidget::handleNodePointerPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode,
                                          QMouseEvent *event, const Canvas::Point2D &worldPos) {
    float localX = worldPos.x - hitNode->getBounds().x;
    float localY = worldPos.y - hitNode->getBounds().y;
    float nw = hitNode->getBounds().width;
    float hdrH = hitNode->getHeaderHeight();

    if (handleNodeHeaderPress(hitNode, localX, localY, event, worldPos))
        return true;
    if(hitNode->getKind()==Canvas::NodeKind::ImageViewer){
        const Canvas::ImageViewerLayout layout(*hitNode);
        if(layout.toggle.contains(localX,localY)){
            finishInNodeTextEdit();hitNode->setProperty("viewer_prompt_collapsed",layout.collapsed?"0":"1");
            Rendering::ToggleAnimationManager::instance().animate(hitNode->getId(),9100,layout.collapsed,[canvas=QPointer<CanvasWidget>(this),id=hitNode->getId()]{
                if(canvas){canvas->m_imageRenderer->getNodeUiRenderer().invalidateNode(id);canvas->update();}
            });
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();return true;
        }
        if(layout.ocr.contains(localX,localY)){imageToTextForViewer(hitNode);return true;}
        if(!layout.vector.isEmpty()&&layout.vector.contains(localX,localY)){
            QString error;
            if(Services::VectorClipboard::copySvgFile(QString::fromStdString(hitNode->getImagePathA()),&error))
                emit statusMessageChanged(tr("Vector copied: paste it into Photoshop with Ctrl+V and choose Shape Layer"));
            else emit statusMessageChanged(tr("Copy vector: ")+error);
            return true;
        }
        if(layout.copy.contains(localX,localY)){
            QApplication::clipboard()->setText(Canvas::CanvasTextController::fieldText(*hitNode,"viewer_prompt"));return true;
        }
    }
    if(event->button()==Qt::LeftButton&&(hitNode->getKind()==Canvas::NodeKind::TextInput||hitNode->getKind()==Canvas::NodeKind::PromptProcessor||hitNode->getKind()==Canvas::NodeKind::ImageEditor||hitNode->getKind()==Canvas::NodeKind::ImageViewer)) {
        if(const auto field=Canvas::NodeLayout::hitTestTextField(*hitNode,{localX,localY});field&&field->multiline) {
            const auto scroll=Canvas::TextFieldScroll::measure(*hitNode,*field,m_textController);
            if(scroll.maximum>0 && scroll.track.adjusted(-2,0,2,0).contains({localX,localY})) {
                if(!m_textController.isFieldActive(hitNode->getId(),field->fieldKey))startInNodeTextEdit(hitNode,field->fieldKey,{-1,-1});
                setProperty("textScrollNode",QVariant::fromValue<qulonglong>(hitNode->getId()));
                setProperty("textScrollField",QString::fromStdString(field->fieldKey));
                setProperty("textScrollGrab",scroll.thumb.contains({localX,localY})?localY-scroll.thumb.top():scroll.thumb.height()/2);
                setProperty("textScrollMaximum",scroll.maximum);
                mouseMoveEvent(event);event->accept();return true;
            }
        }
    }
    if(hitNode->getKind()==Canvas::NodeKind::MediaViewer&&!Canvas::NodePresentation::simple()){handleMediaViewerMousePress(hitNode,localX,localY);return true;}
    if(hitNode->getKind()==Canvas::NodeKind::ImageViewer){
        if(const auto field=Canvas::NodeLayout::hitTestTextField(*hitNode,{localX,localY})){
            if(!m_textController.isFieldActive(hitNode->getId(),field->fieldKey))startInNodeTextEdit(hitNode,field->fieldKey,{localX,localY});
            return m_textController.handleMousePress(m_scene,hitNode->getId(),{localX,localY},event->button(),event->modifiers());
        }
        if(Canvas::ImageViewerLayout(*hitNode).details.contains(localX,localY))return true;
    }
    if(Canvas::NodePresentation::simple()) {
        const auto field=Canvas::NodeLayout::hitTestTextField(*hitNode,{localX,localY});
        if(field && !m_textController.isFieldActive(hitNode->getId(),field->fieldKey))
            startInNodeTextEdit(hitNode,field->fieldKey,{localX,localY});
        return m_textController.handleMousePress(m_scene,hitNode->getId(),QPointF(localX,localY),event->button(),event->modifiers());
    }
    // Image Input owns its preview gestures and attachment/result drags. The generic
    // image drag candidate must not intercept crop/frame/divider gestures.
    if (hitNode->getKind() == Canvas::NodeKind::ImageInput)
        return handleImageInputBodyPress(hitNode, localX, localY, event, worldPos);
    // 2. Node Body Interactions (localY > hdrH)
    // Check floating image action pill buttons
    const int imageAction =
        hitNode->getKind() == Canvas::NodeKind::ImageOutput
            ? (hitNode->isGenerating()
                   ? -1
                   : Canvas::ImageOutputLayout(*hitNode).actionAt(QPointF(localX, localY)))
            : (hitNode->isImageAreaHovered() ? hitNode->getHoveredImageActionBtn() : -1);
    if (imageAction >= 0) {
        int btn = imageAction;
        // Image Viewer pill: slot 2 is "detach" (action 3), slot 3 "open in Image Input" (action 4), slot 4 "clear" (action 2).
        if (hitNode->getKind() == Canvas::NodeKind::ImageViewer && btn >= 2)
            btn = btn == 2 ? 3 : btn == 3 ? 4 : 2;
        std::string imgPath =
            !hitNode->getOutputImagePath().empty() ? hitNode->getOutputImagePath() : hitNode->getImagePathA();
        if(hitNode->getKind()==Canvas::NodeKind::ImageEditor)imgPath=Canvas::ImageEditorLayout::resultPath(*hitNode);
        if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
            if (btn == 0) { // Download / Save
                QString error;
                const auto savePath = Services::StoragePaths::copyFile(
                    QString::fromStdString(imgPath), Services::StoragePaths::Category::Images, &error,
                    QString::fromStdString(hitNode->getTitle()));
                emit statusMessageChanged(savePath.isEmpty() ? error : "Saved image to: " + savePath);
                return true;
            } else if (btn == 1) { // Copy
                QImage img(QString::fromStdString(imgPath));
                if (!img.isNull()) {
                    QApplication::clipboard()->setImage(img);
                    emit statusMessageChanged("Image copied to clipboard");
                }
                return true;
            } else if (btn == 3) { // Detach to canvas as a plain image entity
                const auto bounds = hitNode->getBounds();
                importImagesAsEntities({QString::fromStdString(imgPath)},
                                       {bounds.right() + 30.f + bounds.width * .5f, bounds.y + bounds.height * .5f});
                hitNode->setImageAreaHovered(false);
                hitNode->setHoveredImageActionBtn(-1);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                return true;
            } else if (btn == 4) { // Replace this viewer with an Image Input node holding the same image
                const auto bounds = hitNode->getBounds();
                auto input = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput, m_scene.generateId(), bounds.x,
                                                              bounds.y, "Image Input");
                if (input) {
                    m_scene.clearSelection();
                    input->setSelected(true);
                    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(
                        &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{input}));
                    appendImageInputFiles(input, {QString::fromStdString(imgPath)});
                    m_commandHistory.executeCommand(std::make_unique<Commands::DeleteEntitiesCommand>(
                        &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{hitNode}));
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(input->getId());
                    update();
                    emit statusMessageChanged("Opened the image in Image Input");
                }
                return true;
            } else if (btn == 2) { // Close / Clear
                if(hitNode->getKind()==Canvas::NodeKind::ImageEditor)hitNode->clearEditorOutputImages();
                else hitNode->setImagePathA("");
                hitNode->setOutputImagePath("");
                hitNode->setImageAreaHovered(false);
                hitNode->setHoveredImageActionBtn(-1);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Image removed from node");
                return true;
            }
        }
    }

    // If clicked inside body with an image, prepare for dragging the image out
    std::string currImg =
        !hitNode->getOutputImagePath().empty() ? hitNode->getOutputImagePath() : hitNode->getImagePathA();
    if (!currImg.empty() && QFile::exists(QString::fromStdString(currImg))) {
        m_dragImageStartPos = event->pos();
        m_dragImageCandidateNodeId = hitNode->getId();
    }

    if (hitNode->getKind() == Canvas::NodeKind::TextInput) {
        if (handleTextInputBodyPress(hitNode, localX, localY, event, worldPos))
            return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::ImageEditor) {
        if (handleImageEditorBodyPress(hitNode, localX, localY, event, worldPos))
            return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::ImageInput) {
        if (handleImageInputBodyPress(hitNode, localX, localY, event, worldPos))
            return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::ImageOutput) {
        if (handleImageOutputBodyPress(hitNode, localX, localY, event, worldPos))
            return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::ImageViewer ||
               hitNode->getKind() == Canvas::NodeKind::ImageInput) {
        float nw = hitNode->getBounds().width;
        float nh = hitNode->getBounds().height;
        QRectF imgBox(10, hdrH + 6.0f, nw - 20.0f, nh - (hdrH + 6.0f) - 10.0f);

        if (hitNode->getKind() == Canvas::NodeKind::ImageViewer) {
            const Canvas::ImageViewerLayout layout(*hitNode);
            imgBox=layout.image;
            auto gallery = hitNode->getGallerySources();
            if (gallery.size() > 1) {
                float pillW = 86.0f;
                float pillH = 20.0f;
                QRectF gPill(imgBox.right() - pillW - 8.0f, imgBox.bottom() - pillH - 8.0f, pillW, pillH);
                if (gPill.contains(localX, localY)) {
                    if (localX <= gPill.left() + 22.0f) {
                        hitNode->cycleGallery(-1);
                        hitNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        m_imageLoader.queueLoad(hitNode->getId(), hitNode->getImagePathA(), true);
                        update();
                        emit statusMessageChanged(QString("Gallery %1 / %2")
                                                      .arg(hitNode->getGalleryIndex() + 1)
                                                      .arg(gallery.size()));
                        return true;
                    } else if (localX >= gPill.left() + 64.0f) {
                        hitNode->cycleGallery(1);
                        hitNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        m_imageLoader.queueLoad(hitNode->getId(), hitNode->getImagePathA(), true);
                        update();
                        emit statusMessageChanged(QString("Gallery %1 / %2")
                                                      .arg(hitNode->getGalleryIndex() + 1)
                                                      .arg(gallery.size()));
                        return true;
                    }
                }
            }
        }

        if (imgBox.contains(localX, localY)) {
            m_clickCandidateImageBox = true;
            m_clickCandidateNodeId = hitNode->getId();
            m_clickCandidateMousePos = event->pos();
            std::string curImg = !hitNode->getOutputImagePath().empty() ? hitNode->getOutputImagePath()
                                                                        : hitNode->getImagePathA();
            if (!curImg.empty() && QFile::exists(QString::fromStdString(curImg))) {
                m_dragImageStartPos = event->pos();
                m_dragImageCandidateNodeId = hitNode->getId();
            }
            return true;
        }
    } else if (hitNode->getKind() == Canvas::NodeKind::IconConverter) {
        handleIconConverterMousePress(hitNode, localX, localY, event);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::ComfyWorkflow) {
        float nw = hitNode->getBounds().width;
        float nh = hitNode->getBounds().height;
        float contentW = nw - 20.0f;
        float btnH = 28.0f;
        float btnY = nh - 12.0f - btnH;
        QRectF runBtn(10, btnY, (contentW - 8.0f) * 0.65f, btnH);
        QRectF cfgBtn(runBtn.right() + 8.0f, btnY, contentW - runBtn.width() - 8.0f, btnH);

        if (runBtn.contains(localX, localY)) {
            executeChainForNode(hitNode);
            return true;
        }
        if (cfgBtn.contains(localX, localY)) {
            openComfyWorkflowModalForNode(hitNode);
            return true;
        }
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::GeminiChat) {
        handleGeminiChatMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::PromptProcessor) {
        handlePromptProcessorMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::Translator) {
        handleTranslatorMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::PromptSanitizer) {
        handlePromptSanitizerMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::PromptAnalyzer) {
        handlePromptAnalyzerMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::ImageAnalyzer) {
        handleImageAnalyzerMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::DataReader) {
        handleDataReaderMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::Note) {
        handleNoteMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::PromptSequenceEditor) {
        handlePromptSequenceEditorMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::ImageSequenceGenerator) {
        handleImageSequenceGeneratorMousePress(hitNode, localX, localY);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::ThreeDGenerator) {
        handleThreeDGeneratorMousePress(hitNode, localX, localY, event);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::ThreeDViewer) {
        handleThreeDViewerMousePress(hitNode, localX, localY, event);
        return true;
    } else if (hitNode->getKind() == Canvas::NodeKind::BatchPrepare) {
        handleBatchPrepareMousePress(hitNode, localX, localY, event);
        return true;
    } else {
        auto hitField = Canvas::NodeLayout::hitTestTextField(*hitNode, QPointF(localX, localY));
        if (hitField) {
            startInNodeTextEdit(hitNode, hitField->fieldKey, QPointF(localX, localY));
        }
        return true;
    }

    return false;
}
} // namespace UI
