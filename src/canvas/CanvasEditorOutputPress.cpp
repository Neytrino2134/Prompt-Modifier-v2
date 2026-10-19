#include "ImageEditorLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/ToggleAnimationManager.h"
#include "../app/PromptLibraryPanel.h"
#include "../app/DictationDialog.h"

namespace UI {

bool CanvasWidget::handleEditorOutputPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                           float localY, QMouseEvent *event,
                                           const Canvas::Point2D &worldPos) {
    const Canvas::ImageEditorLayout layout(*hitNode);
    const float rightX = layout.rightX, rightW = layout.rightW, contentY = layout.contentY;
    // ==========================================
    // 2. RIGHT PANE INTERACTIONS
    // ==========================================
    if (localX >= rightX && localX <= rightX + rightW) {
        // (A) Output Header Bar
        float outHdrY = contentY;
        float outHdrH = 26.0f;
        if (localY >= outHdrY && localY <= outHdrY + outHdrH) {
            const QPointF local(localX, localY);
            if (Canvas::EditorCanvasPaging::previous(rightX + 340, outHdrY).contains(local) ||
                Canvas::EditorCanvasPaging::next(rightX + 340, outHdrY).contains(local)) {
                Canvas::EditorCanvasPaging::turn(
                    *hitNode, true,
                    Canvas::EditorCanvasPaging::next(rightX + 340, outHdrY).contains(local) ? 1 : -1);
                update();
                return true;
            }
            if (layout.clearOutputs().contains(local)) {
                hitNode->clearEditorOutputImages();
                hitNode->setOutputImagePath("");
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Cleared output images state");
                return true;
            }
        }

        // (B) Toolbar (Range selector & action buttons)
        float toolY = outHdrY + outHdrH + 6.0f;
        float toolH = 28.0f;
        if (localY >= toolY && localY <= toolY + toolH) {
            // Left range steppers
            float rX = rightX + 6.0f;
            if (localX >= rX && localX <= rX + 44.0f) {
                // Range Start ⇅
                int curStart = hitNode->getEditorRangeStart();
                hitNode->setEditorRangeStart(curStart >= Canvas::EditorCanvasPaging::outputCount(*hitNode) ? 1 : curStart + 1);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
            rX += 64.0f;
            if (localX >= rX && localX <= rX + 44.0f) {
                // Range End ⇅
                int curEnd = hitNode->getEditorRangeEnd();
                hitNode->setEditorRangeEnd(curEnd >= Canvas::EditorCanvasPaging::outputCount(*hitNode) ? 1 : curEnd + 1);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
            rX += 48.0f;
            if (localX >= rX && localX <= rX + 24.0f) {
                // Apply range check
                int rS = hitNode->getEditorRangeStart();
                int rE = hitNode->getEditorRangeEnd();
                int totalFrames = Canvas::EditorCanvasPaging::outputCount(*hitNode);
                for (int i = 0; i < totalFrames; ++i) {
                    hitNode->setEditorOutputChecked(i, (i + 1 >= rS && i + 1 <= rE));
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged(QString("Selected range %1 to %2").arg(rS).arg(rE));
                return true;
            }

            // Right Action Buttons: [✓] [⊘] [⇄] [▶] [⬇] [📁] [🗑️] [🔄]
            float tBtnW = 24.0f;
            float tBtnGap = 4.0f;
            float tStartX = rightX + rightW - (8 * (tBtnW + tBtnGap)) - 4.0f;
            if (localX >= tStartX) {
                int tIdx=-1;for(int i=0;i<8;++i)if(layout.toolbar(i).contains(QPointF(localX,localY)))tIdx=i;if(tIdx<0)return true;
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
        float outGridH = botCtrlY - outGridY - 6.0f;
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
                hitNode->setProperty("editor_drag_source", "output");
                const auto &outs = hitNode->getEditorOutputImages();
                std::string cardImg = (cardIdx < static_cast<int>(outs.size())) ? outs[cardIdx] : "";
                if (cardImg.empty() && cardIdx == 0)
                    cardImg = hitNode->getOutputImagePath();

                if (!cardImg.empty() && QFile::exists(QString::fromStdString(cardImg))) {
                    m_dragImageStartPos = event->pos();
                    m_dragImageCandidateNodeId = hitNode->getId();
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

} // namespace UI
