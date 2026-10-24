#include "ImageEditorLayout.h"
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
        if(!hitNode->isSequenceMode())hitNode->setProperty(Canvas::GalleryPreviewSize::key(true),std::to_string(std::min(112,Canvas::GalleryPreviewSize::get(*hitNode,true,112))));
        Canvas::GalleryPreviewSize::change(*hitNode,true,112,i?1:-1);
        if(!hitNode->isSequenceMode())hitNode->setProperty(Canvas::GalleryPreviewSize::key(true),std::to_string(std::min(112,Canvas::GalleryPreviewSize::get(*hitNode,true,112))));
        hitNode->setProperty("editor_output_page","0");
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();return true;
    }
    const float rightX = layout.rightX, rightW = layout.rightW, contentY = layout.contentY;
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

} // namespace UI
