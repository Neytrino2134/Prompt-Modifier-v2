#include "ImageEditorLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/ToggleAnimationManager.h"
#include "../app/PromptLibraryPanel.h"
#include "../app/DictationDialog.h"

namespace UI {

bool CanvasWidget::handleImageEditorBodyPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode,
                                              float localX, float localY, QMouseEvent *event,
                                              const Canvas::Point2D &worldPos) {
    const Canvas::ImageEditorLayout layout(*hitNode);
    for(bool output:{false,true})if(Canvas::EditorCanvasPaging::pageCount(*hitNode,output)>1 && layout.scrollTrack(output).adjusted(-3,0,3,0).contains(QPointF(localX,localY))) {
        const auto thumb=Canvas::EditorCanvasPaging::scrollThumb(*hitNode,output);
        const double offset=thumb.contains(QPointF(localX,localY))?localY-thumb.top():thumb.height()/2;
        setProperty("editorScrollNode",QVariant::fromValue<qulonglong>(hitNode->getId()));
        setProperty("editorScrollOutput",output);setProperty("editorScrollOffset",offset);
        Canvas::EditorCanvasPaging::scrollTo(*hitNode,output,localY-offset);
        update();event->accept();return true;
    }
    if(layout.divider().adjusted(0,-3,0,3).contains(QPointF(localX,localY))) { // drag: resize the input window vs. the prompt block
        setProperty("editorLowerResizeNode",QVariant::fromValue<qulonglong>(hitNode->getId()));
        setProperty("editorLowerResizeStartY",worldPos.y);
        setProperty("editorLowerResizeStartExtra",layout.lowerExtra);
        m_dragImageCandidateNodeId=0;event->accept();return true;
    }
    if(!hitNode->isSequenceMode()&&(layout.control(32).contains(QPointF(localX,localY))||layout.control(33).contains(QPointF(localX,localY))))return true;
    const int control = layout.controlAt(QPointF(localX, localY), hitNode->isSequenceMode());
    // Widget position of a button's bottom-left corner: generation menus open there, left-aligned.
    const auto below = [&](const QRectF &rect) {
        const auto bounds = hitNode->getBounds();
        const auto screen = m_camera.worldToScreen(bounds.x + float(rect.left()), bounds.y + float(rect.bottom()), width(), height());
        return QPoint(qRound(screen.x), qRound(screen.y));
    };
    if (control >= 0) {
        // A control press is never the start of an image drag-out. Menus below open inside this
        // press, and a stale candidate let the held button start a blocking QDrag over the menu.
        m_dragImageCandidateNodeId = 0;
        m_clickCandidateImageBox = false;
        m_clickCandidateNodeId = 0;
        // The menu takes the mouse, so the canvas never sees the cursor leave this control;
        // a stale hover would keep the button marquee re-rendering the node every tick.
        hitNode->setHoveredEditorControl(-1);
        if(control>=80&&control<=85) {
            const bool output=control>=83;const int mode=(control-80)%3;
            if(!output&&hitNode->isGenerating())return true;
            const bool bankB=!output&&Canvas::EditorCanvasPaging::sourceB(*hitNode);const int count=output?Canvas::EditorCanvasPaging::outputCount(*hitNode):bankB?std::min(64,std::max(int(hitNode->getEditorInputImagesB().size()),hitNode->getImagePathB().empty()?0:1)):std::min(64,std::max(int(hitNode->getEditorInputImages().size()),hitNode->getImagePathA().empty()?0:1));
            for(int i=0;i<count;++i){const bool current=output?hitNode->isEditorOutputChecked(i):hitNode->isEditorInputChecked(i,bankB);const bool value=mode==0?true:mode==1?false:!current;if(output)hitNode->setEditorOutputChecked(i,value);else hitNode->setEditorInputChecked(i,value,bankB);}
        } else if (control == 0)
            showModelSelectionMenu(hitNode, below(layout.model()));
        else if (control == 1)
            showAspectRatioMenu(hitNode, below(layout.more(false)));
        else if (control == 2)
            showResolutionMenu(hitNode, below(layout.more(true)));
        else if (control == 8 || control == 9)
            applyEditorModel(hitNode, QString::fromStdString(Canvas::ImageEditorLayout::favoriteModel(*hitNode, control == 9)));
        else if (control >= 140 && control <= 142) {
            if (control == 140) hitNode->setProperty("provider", "comfy-local");
            else applyEditorModel(hitNode, QString::fromStdString(Canvas::ImageEditorLayout::favoriteModel(*hitNode, control == 141)));
        } else if (control >= 150 && control <= 153) {
            static const char *values[] = {"auto", "low", "medium", "high"};
            if (Services::Models::qualities(QString::fromStdString(hitNode->getModel())).contains(values[control - 150]))
                hitNode->setQuality(values[control - 150]);
        } else if (control >= 160 && control <= 162) { // Nano Banana 2.1 thinking level
            static const char *levels[] = {"minimal", "medium", "high"};
            hitNode->setProperty("gemini_thinking", levels[control - 160]);
        } else if (control == 170 || control == 171) { // Nano Banana 2.1 Google Search grounding off / on
            hitNode->setProperty("gemini_search", control == 171 ? "1" : "0");
        } else if (control == 3) {
            hitNode->setAutoDownload(!hitNode->isAutoDownload());
            Rendering::ToggleAnimationManager::instance().animate(
                hitNode->getId(), 3, hitNode->isAutoDownload(), [this, id = hitNode->getId()] {
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
                    update();
                });
        } else if (control == 4)
            showQualityMenu(hitNode, below(layout.moreQuality()));
        else if (control == 6) {
            if (!hitNode->isGenerating())
                generateImageEditorForNode(hitNode);
        } else if (control >= 10 && control < 14) {
            const auto value = Canvas::ImageEditorLayout::quickRatios[control - 10];
            if (Services::Models::ratios(QString::fromStdString(hitNode->getModel())).contains(value))
                hitNode->setAspectRatio(value.toStdString());
        } else if (control >= 20 && control < 24) {
            const auto value = Canvas::ImageEditorLayout::quickResolutions[control - 20];
            if (Services::Models::resolutions(QString::fromStdString(hitNode->getModel())).contains(value))
                hitNode->setResolution(value.toStdString());
        } else if (control == 30) {
            hitNode->setBatchApiMode(!hitNode->isBatchApiMode());
            Rendering::ToggleAnimationManager::instance().animate(
                hitNode->getId(), 30, hitNode->isBatchApiMode(), [this, id = hitNode->getId()] {
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
                    update();
                });
        } else if (control == 50) {
            showPromptCatalogMenuUnder(hitNode, Canvas::ImageEditorLayout(*hitNode).promptLibrary());
            return true;
        } else if (control == 51) {
            PromptLibraryPanel panel(Services::PromptLibrary::instance(), this);
            panel.place(mapToGlobal(event->pos()));
            if (panel.exec() == QDialog::Accepted && !panel.selection.trimmed().isEmpty()) {
                m_textController.finishEditing(m_scene);
                auto current = QString::fromStdString(hitNode->getContentText());
                if (!current.isEmpty())
                    current += "\n";
                m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(
                    hitNode, (current + panel.selection).toStdString()));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
            }
            return true;
        } else if (control == 55) {
            clearNodeTextField(hitNode);return true;
        } else if (control == 52) {
            openPromptLibrary(hitNode);
            return true;
        } else if (control == 53) {
            static const QStringList keywords = {"cyberpunk samurai", "neon city rain reflections",
                                                 "8k resolution",     "cinematic lighting",
                                                 "octane render",     "photorealistic",
                                                 "volumetric fog",    "dramatic lighting",
                                                 "hyperdetailed",     "unreal engine 5",
                                                 "concept art",       "matte painting",
                                                 "masterpiece"};
            static int index = 0;
            m_textController.finishEditing(m_scene);
            auto current = QString::fromStdString(hitNode->getContentText());
            if (!current.isEmpty())
                current += ", ";
            m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(
                hitNode, (current + keywords[index++ % keywords.size()]).toStdString()));
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return true;
        } else if (control == 54) {
            for (auto *existing : findChildren<QDialog *>("DictationDialog")) {
                if (existing->property("dictationNode").toULongLong() == hitNode->getId()) {
                    existing->show();
                    existing->raise();
                    existing->activateWindow();
                    return true;
                }
            }
            auto *dialog = new DictationDialog(this);
            dialog->setProperty("dictationNode", QVariant::fromValue(qulonglong(hitNode->getId())));
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            connect(dialog, &QDialog::accepted, this, [this, dialog, hitNode] {
                if (dialog->transcript().trimmed().isEmpty() ||
                    m_scene.getEntity(hitNode->getId()) != hitNode)
                    return;
                m_textController.finishEditing(m_scene);
                auto current = QString::fromStdString(hitNode->getContentText());
                if (!current.isEmpty())
                    current += "\n";
                m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(
                    hitNode, (current + dialog->transcript()).toStdString()));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
            });
            dialog->show();
            return true;
        } else if (!hitNode->isGenerating()) {
            if (control == 31) {
                hitNode->setSequenceMode(!hitNode->isSequenceMode());
                hitNode->setProperty("editor_output_page","0");
                hitNode->setEditorSelectedOutputIndex(0);m_readerProjectionDirty=true;
                Rendering::ToggleAnimationManager::instance().animate(
                    hitNode->getId(), 31, hitNode->isSequenceMode(), [this, id = hitNode->getId()] {
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
                        update();
                    });
            } else if (control == 32)
                hitNode->setSequentialCombinationMode(!hitNode->isSequentialCombinationMode());
            else if (control == 33)
                hitNode->setSequentialPromptMode(!hitNode->isSequentialPromptMode());
            else if (control == 34)
                hitNode->setSequentialEditingWithPrompts(!hitNode->isSequentialEditingWithPrompts());
            if (hitNode->isSequentialEditingWithPrompts()) {
                hitNode->setSequentialCombinationMode(false);
                hitNode->setSequentialPromptMode(true);
            }
        }
        hitNode->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
        return true;
    }

    if (handleEditorInputPress(hitNode, localX, localY, event, worldPos))
        return true;
    if (handleEditorOutputPress(hitNode, localX, localY, event, worldPos))
        return true;
    return false;
}

} // namespace UI
