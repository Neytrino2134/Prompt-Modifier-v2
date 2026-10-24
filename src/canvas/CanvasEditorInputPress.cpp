#include "ImageEditorLayout.h"
#include "ImageInputSources.h"
#include "CanvasWidgetSupport.h"
#include "rendering/ToggleAnimationManager.h"
#include "../app/PromptLibraryPanel.h"
#include "../app/DictationDialog.h"

namespace UI {

bool CanvasWidget::handleEditorInputPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                          float localY, QMouseEvent *event, const Canvas::Point2D &worldPos) {
    const Canvas::ImageEditorLayout layout(*hitNode);
    for(int i=0;i<2;++i)if(layout.previewSizeButton(false,i).contains(QPointF(localX,localY))) {
        Canvas::GalleryPreviewSize::change(*hitNode,false,96,i?1:-1);
        hitNode->setProperty(Canvas::EditorCanvasPaging::key(*hitNode,false),"0");
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();return true;
    }
    const bool bankB=Canvas::EditorCanvasPaging::sourceB(*hitNode);
    if(layout.inputHeaderAction(4).contains(QPointF(localX,localY))){pasteIntoImageEditor(hitNode,true);return true;}
    if(layout.inputHeaderAction(3).contains(QPointF(localX,localY))){embedConnectedImages(hitNode,bankB);return true;}
    const int imageIndex=Canvas::EditorCanvasPaging::inputCell(*hitNode,{localX,localY});
    if(imageIndex>=0&&!Canvas::ImageInputSources::linked(*hitNode,imageIndex,bankB)) {
        const int cell=imageIndex-Canvas::EditorCanvasPaging::page(*hitNode,false)*layout.galleryColumns(false);
        if(layout.inputClose(cell).contains(QPointF(localX,localY))){auto local=Canvas::ImageInputSources::manual(*hitNode,bankB);const int index=imageIndex-Canvas::ImageInputSources::linkedCount(*hitNode,bankB);if(index>=0&&index<int(local.size()))local.erase(local.begin()+index);Canvas::ImageInputSources::setManual(*hitNode,local,bankB);m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();return true;}
    }
    const float leftW = layout.leftW, leftX = layout.leftX, contentY = layout.contentY;
    // ==========================================
    // 1. LEFT PANE INTERACTIONS
    // ==========================================
    if (localX >= leftX && localX <= leftX + leftW) {
        // (A) Input Images Header Icons
        float inHdrY = contentY;
        float inHdrH = 26.0f;
        if (localY >= inHdrY && localY <= inHdrY + inHdrH) {
            const QPointF local(localX, localY);
            if (Canvas::EditorCanvasPaging::bank(inHdrY, leftX).contains(local)) {
                hitNode->setProperty("editor_source_bank",
                                     Canvas::EditorCanvasPaging::sourceB(*hitNode) ? "A" : "B");
                update();
                return true;
            }
            if (Canvas::EditorCanvasPaging::previous(leftX + 112, inHdrY).contains(local) ||
                Canvas::EditorCanvasPaging::next(leftX + 112, inHdrY).contains(local)) {
                Canvas::EditorCanvasPaging::turn(
                    *hitNode, false,
                    Canvas::EditorCanvasPaging::next(leftX + 112, inHdrY).contains(local) ? 1 : -1);
                update();
                return true;
            }
            if (hitNode->isGenerating())
                return true;
            float iconX = leftX + leftW - 20.0f;
            if (layout.inputHeaderAction(0).contains(local)) {
                // Add/Paste images from files
                QStringList files = QFileDialog::getOpenFileNames(
                    this, "Select Images for Input Grid",
                    Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                    "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                if (!files.isEmpty()) {
                    auto curImgs = Canvas::ImageInputSources::manual(*hitNode,bankB);
                    for (const auto &f : files) {
                        if (curImgs.size() < Canvas::EditorCanvasPaging::limit) {
                            curImgs.push_back(f.toStdString());
                        }
                    }
                    if (Canvas::EditorCanvasPaging::sourceB(*hitNode)) {
                        Canvas::ImageInputSources::setManual(*hitNode,curImgs,true);
                    } else {
                        Canvas::ImageInputSources::setManual(*hitNode,curImgs,false);
                    }
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    emit statusMessageChanged(QString("Added %1 input images").arg(files.size()));
                }
                return true;
            } else if (layout.inputHeaderAction(1).contains(local)) {
                openNodeInspector(hitNode);
                return true;
            } else if (layout.inputHeaderAction(2).contains(local)) {
                Canvas::ImageInputSources::setManual(*hitNode,{},bankB);
                hitNode->setProperty(Canvas::EditorCanvasPaging::key(*hitNode, false), "0");
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Cleared all input images");
                return true;
            }
        }

        // (B) Input Grid (4x3 slots)
        float inGridY = float(layout.inputCard(0).y());
        int inCols = layout.galleryColumns(false);
        int inRows = layout.galleryRows(false);
        float slotGap = layout.galleryGap();
        float slotW = float(layout.inputCard(0).width());
        float slotH = float(layout.inputCard(0).height());
        float inGridH = inRows * slotH + (inRows - 1) * slotGap;

        if (localY >= inGridY && localY <= inGridY + inGridH) {
            int c = std::clamp(static_cast<int>((localX - float(layout.inputCard(0).x())) / (slotW + slotGap)), 0, inCols - 1);
            int r = std::clamp(static_cast<int>((localY - inGridY) / (slotH + slotGap)), 0, inRows - 1);
            int slotIdx = Canvas::EditorCanvasPaging::inputCell(*hitNode, QPointF(localX, localY));
            if (slotIdx < 0 || slotIdx >= Canvas::EditorCanvasPaging::limit || hitNode->isGenerating())
                return true;
            float sx = float(layout.inputCard(0).x()) + c * (slotW + slotGap);
            float sy = inGridY + r * (slotH + slotGap);

            // Checkbox click (top-left 16x16)
            if (!Canvas::EditorCanvasPaging::sourceB(*hitNode) && localX <= sx + 18.0f &&
                localY <= sy + 18.0f) {
                hitNode->setEditorInputChecked(slotIdx, !hitNode->isEditorInputChecked(slotIdx));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }

            // Slot Body Click: if empty browse, if filled select or prepare drag
            auto inImgs = Canvas::EditorCanvasPaging::editableInputs(*hitNode);
            const int totalImages = inImgs.empty()
                                        ? (Canvas::EditorCanvasPaging::fallback(*hitNode).empty() ? 0 : 1)
                                        : static_cast<int>(inImgs.size());
            if (slotIdx > totalImages)
                return true;
            std::string existingPath = (slotIdx < static_cast<int>(inImgs.size())) ? inImgs[slotIdx] : "";
            if (existingPath.empty() && slotIdx == 0)
                existingPath = Canvas::EditorCanvasPaging::fallback(*hitNode);

            if (!existingPath.empty() && QFile::exists(QString::fromStdString(existingPath))) {
                if (Canvas::EditorCanvasPaging::sourceB(*hitNode))
                    hitNode->setProperty("editor_selected_b_index", std::to_string(slotIdx));
                else
                    hitNode->setSelectedSourceFrameIndex(slotIdx);
                hitNode->setProperty("editor_drag_source",
                                     Canvas::EditorCanvasPaging::sourceB(*hitNode) ? "B" : "A");
                m_dragImageStartPos = event->pos();
                m_dragImageCandidateNodeId = hitNode->getId();
                setProperty("editorInputPreviewPath",QString::fromStdString(existingPath));
                emit statusMessageChanged(QString("Selected input slot #%1").arg(slotIdx + 1));
            } else {
                QString selFile = QFileDialog::getOpenFileName(
                    this, QString("Select Image for Slot #%1").arg(slotIdx + 1),
                    Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                    "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                if (!selFile.isEmpty()) {
                    Canvas::ImageInputSources::append(*hitNode,{selFile.toStdString()},bankB);
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    emit statusMessageChanged(QString("Loaded image into slot #%1").arg(slotIdx + 1));
                }
            }
            return true;
        }

        // (E) Multiline text area click -> start in-node edit
        if (layout.prompt().contains(localX, localY)) {
            startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
            return true;
        }
    }

    return false;
}

} // namespace UI
