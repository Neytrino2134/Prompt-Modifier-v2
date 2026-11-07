#include "NoteLayout.h"
#include "app/Localization.h"
#include "../app/ColorPresetMenu.h"
#include <QThreadPool>
#include "CanvasWidgetSupport.h"
#include "TextInputLayout.h"
#include "../app/PromptLibraryPanel.h"
#include "../app/DictationDialog.h"
#include <QScopeGuard>

namespace UI {

void CanvasWidget::syncNoteImageConnections(const std::shared_ptr<Canvas::NodeEntity>& node) {
    for(const auto& [id,connection]:m_scene.getAllConnections()) {
        if(!connection||connection->getFromNodeId()!=node->getId()||connection->getFromPortId()!="out_images")continue;
        auto target=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(connection->getToNodeId()));
        if(target&&target->getKind()==Canvas::NodeKind::ImageEditor)syncEditorImages(target);
    }
}

void CanvasWidget::appendNoteImages(const std::shared_ptr<Canvas::NodeEntity>& node,const QStringList& paths) {
    if(!node||m_scene.getEntity(node->getId())!=node)return;
    finishInNodeTextEdit();auto state=Core::Text::NoteNodeState::fromNode(*node);
    for(const auto& path:paths)if(QFileInfo::exists(path))state.references.push_back({QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString(),path.toStdString(),{}});
    state.activeTab="reference";state.saveToNode(*node);
    syncNoteImageConnections(node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
}
void CanvasWidget::handleNoteMousePress(const std::shared_ptr<Canvas::NodeEntity>& node,float localX,float localY) {
    if(!node||node->isCollapsed())return;
    const QPointF point(localX,localY);
    auto state=Core::Text::NoteNodeState::fromNode(*node);const Canvas::NoteLayout l(*node,state);int c=l.hit(point);
    auto save=[&]{state.saveToNode(*node);if(c>=1000)syncNoteImageConnections(node);m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();};
    if(c==15||c==16){finishInNodeTextEdit();Canvas::GalleryPreviewSize::change(*node,false,184,c==16?1:-1);node->setProperty("note_page","0");m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();return;}
    if(c==0||c==1){finishInNodeTextEdit();state.activeTab=c?"reference":"note";save();return;}
    if(c==17) {
        // The note's text and font settings leave the node as a plain frame to its right; the note keeps its text.
        finishInNodeTextEdit();
        const auto bounds=node->getBounds();
        auto frame=createTextFrame(QString::fromStdString(node->getContentText()),
            Canvas::Rect{bounds.right()+30.f,bounds.y,std::max(240.f,bounds.width),std::max(120.f,bounds.height*.5f)});
        Canvas::ImageEntity::TextStyle style;
        style.fontSize=state.style.fontSize;style.bold=state.style.isBold;style.italic=state.style.isItalic;
        style.align=state.style.textAlign=="center"?1:state.style.textAlign=="right"?2:0;style.color=state.style.color;
        frame->setTextStyle(style);
        return;
    }
    if(c==2){showPromptCatalogMenuUnder(node,l.library());return;}
    if(c>=3&&c<=10) {
        if(c==3)state.style.fontSize=std::max(10,state.style.fontSize-2);
        if(c==4)state.style.fontSize=std::min(72,state.style.fontSize+2);
        if(c==5)state.style.isBold=!state.style.isBold;
        if(c==6)state.style.isItalic=!state.style.isItalic;
        if(c>=7&&c<=9)state.style.textAlign=c==7?"left":c==8?"center":"right";
        if(c==10){const auto color=pickPresetColor(this,QCursor::pos(),QColor(QString::fromStdString(state.style.color)));if(color&&color->isValid())state.style.color=color->name().toStdString();}
        save();return;
    }
    if(c==12){const auto paths=QFileDialog::getOpenFileNames(this,I18n::text("Add images"),Services::StoragePaths::directory(Services::StoragePaths::Category::Images),"Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff)");appendNoteImages(node,paths);return;}
    if(c==13||c==14){finishInNodeTextEdit();node->setProperty("note_page",std::to_string(std::clamp(l.offset+(c==13?-1:1)*l.capacity(),0,l.maxOffset())));node->markDirty();update();return;}
    if(c==11) {
        if(state.references.empty()||node->getProperty("note_zip_busy","0")=="1")return;
        QVector<Services::ExportFrame> frames;for(int i=0;i<int(state.references.size());++i)frames.push_back({i+1,QString::fromStdString(state.references[i].image)});
        const auto path=Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip,"note_references.zip");
        if(path.isEmpty())return;node->setProperty("note_zip_busy","1");QPointer<CanvasWidget> guard(this);std::weak_ptr<Canvas::NodeEntity> weak=node;
        QThreadPool::globalInstance()->start([guard,weak,frames,path]{const auto result=Services::exportFramesZip(frames,path,"reference");
            if(guard)QMetaObject::invokeMethod(guard,[guard,weak,result,path]{if(!guard)return;if(auto node=weak.lock())node->setProperty("note_zip_busy","0");emit guard->statusMessageChanged(result.error.isEmpty()?I18n::text("Saved ZIP: ")+path:result.error);guard->update();},Qt::QueuedConnection);
        });return;
    }
    if(c>=1000) {
        int index=(c-1000)/10,action=(c-1000)%10;if(index>=int(state.references.size()))return;
        const auto item=state.references[index];
        if(action==1){finishInNodeTextEdit();state.references.erase(state.references.begin()+index);save();return;}
        if(action==2){const auto path=QString::fromStdString(item.image);QPointer<CanvasWidget> guard(this);
            QThreadPool::globalInstance()->start([guard,path]{const QImage image(path);if(guard)QMetaObject::invokeMethod(guard,[guard,image,path]{if(!guard)return;auto* mime=new QMimeData;mime->setUrls({QUrl::fromLocalFile(path)});if(!image.isNull())mime->setImageData(image);QApplication::clipboard()->setMimeData(mime);},Qt::QueuedConnection);});return;}
        if(action==3){bool ok=false;int target=QInputDialog::getInt(this,I18n::text("Image order"),I18n::text("Position"),index+1,1,int(state.references.size()),1,&ok);if(ok){state.references.erase(state.references.begin()+index);state.references.insert(state.references.begin()+target-1,item);save();}return;}
        if(action==4){startInNodeTextEdit(node,"note_caption_"+item.id,point);return;}
        if(action==0){setProperty("noteDragNode",QVariant::fromValue(qulonglong(node->getId())));setProperty("noteDragReference",QString::fromStdString(item.id));setProperty("noteDragStart",mapFromGlobal(QCursor::pos()));return;}
    }
    if(auto field=Canvas::NodeLayout::hitTestTextField(*node,point))startInNodeTextEdit(node,field->fieldKey,point);
}

void CanvasWidget::clearNodeTextField(const std::shared_ptr<Canvas::NodeEntity>& node) {
    m_textController.finishEditing(m_scene);
    m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(node,std::string{}));
    node->setProperty("text_scroll_x_content","0");node->setProperty("text_scroll_y_content","0");
    m_readerProjectionDirty=true;
    for(const auto& [id,connection]:m_scene.getAllConnections())if(connection&&connection->getFromNodeId()==node->getId()) {
        auto target=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(connection->getToNodeId()));
        if(target&&target->getKind()==Canvas::NodeKind::ImageEditor)syncEditorPrompts(target);
    }
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
}

bool CanvasWidget::handleTextInputBodyPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                            float localY, QMouseEvent *event,
                                            const Canvas::Point2D &worldPos) {
    const Canvas::TextInputLayout layout(*hitNode);
    const int control = layout.hit(QPointF(localX, localY));
    if(control==5){clearNodeTextField(hitNode);return true;}
    if(control==6) {
        // The text leaves the node: a plain frame appears to its right and the node keeps its text.
        m_textController.finishEditing(m_scene);
        const auto nodeBounds=hitNode->getBounds();
        createTextFrame(QString::fromStdString(hitNode->getContentText()),
                        Canvas::Rect{nodeBounds.right()+30.f,nodeBounds.y,std::max(240.f,nodeBounds.width),std::max(120.f,nodeBounds.height*.5f)});
        return true;
    }
    auto append = [this, hitNode](const QString& text, const QString& separator=QStringLiteral("\n")) {
        if (text.trimmed().isEmpty() || m_scene.getEntity(hitNode->getId()) != hitNode) return;
        m_textController.finishEditing(m_scene);
        auto current = QString::fromStdString(hitNode->getContentText());
        if (!current.isEmpty()) current += separator;
        m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(hitNode, (current + text).toStdString()));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
    };
    if (control == 0) {
        showPromptCatalogMenuUnder(hitNode, layout.library());
        return true;
    }
    if (control == 4) {
        PromptLibraryPanel panel(Services::PromptLibrary::instance(), this);
        panel.place(mapToGlobal(event->pos()));
        if (panel.exec() == QDialog::Accepted) append(panel.selection);
        return true;
    }
    if (control == 1) { openPromptLibrary(hitNode); return true; }
    if (control == 2) {
        static const QStringList keywords = {"cyberpunk samurai", "neon city rain reflections", "8k resolution", "cinematic lighting", "octane render", "photorealistic", "volumetric fog", "dramatic lighting", "hyperdetailed", "unreal engine 5", "concept art", "matte painting", "masterpiece"};
        static int index = 0;
        append(keywords[index++ % keywords.size()], ", ");
        return true;
    }
    if (control == 3) {
        for (auto* existing : findChildren<QDialog*>("DictationDialog")) {
            if (existing->property("dictationNode").toULongLong() == hitNode->getId()) { existing->show(); existing->raise(); existing->activateWindow(); return true; }
        }
        auto* dialog = new DictationDialog(this);
        dialog->setProperty("dictationNode", QVariant::fromValue(qulonglong(hitNode->getId())));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog, &QDialog::accepted, this, [dialog, append]{ append(dialog->transcript()); });
        dialog->show();
        return true;
    }
    if (layout.field().contains(localX, localY)) {
        startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
        return true;
    }
    return false;
}

bool CanvasWidget::verifyTextInputInteractions(QString* error) {
    auto fail=[error](const char* message){if(error)*error=QString::fromUtf8(message);return false;};
    const auto camera=m_camera;const auto tool=m_currentTool;
    auto node=Canvas::NodeFactory::createTextInputNode(m_scene.generateId(),10000,10000);
    node->setContentText("Existing prompt");m_scene.addEntity(node);m_scene.bringToFront(node->getId());setActiveTool(CanvasTool::Edit);
    const auto cleanup=qScopeGuard([&]{for(auto* dialog:findChildren<QDialog*>("DictationDialog"))dialog->close();m_scene.removeEntity(node->getId());m_commandHistory.clear();m_camera=camera;setActiveTool(tool);});
    m_camera.frameRect(node->getBounds(),width(),height());const Canvas::TextInputLayout layout(*node);
    const auto rect=layout.action(2);const auto bounds=node->getBounds();const auto screen=m_camera.worldToScreen(bounds.x+float(rect.center().x()),bounds.y+float(rect.center().y()),width(),height());const QPointF point(screen.x,screen.y);
    auto click=[&]{QMouseEvent press(QEvent::MouseButtonPress,point,mapToGlobal(point.toPoint()),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);mousePressEvent(&press);QMouseEvent release(QEvent::MouseButtonRelease,point,mapToGlobal(point.toPoint()),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);mouseReleaseEvent(&release);};
    click();auto* dialog=dynamic_cast<DictationDialog*>(findChild<QDialog*>("DictationDialog"));
    if(!dialog || !dialog->isVisible())return fail("Text microphone hit did not open dictation.");
    click();if(findChildren<QDialog*>("DictationDialog").size()!=1)return fail("Text microphone duplicated dictation window.");
    auto* preview=dialog->findChild<QPlainTextEdit*>("dictationPreview");auto* insert=dialog->findChild<QPushButton*>("dictationInsert");
    if(insert->isEnabled())return fail("Empty dictation can be inserted.");preview->setPlainText("Распознанная речь");if(!insert->isEnabled())return fail("Dictation cannot be inserted.");
    const auto review=qEnvironmentVariable("PM_UI_CAPTURE");if(!review.isEmpty())dialog->grab().save(review+"/text-dictation.png");insert->click();
    if(node->getContentText()!=std::string("Existing prompt\nРаспознанная речь"))return fail("Dictation replaced existing content.");
    m_commandHistory.undo();if(node->getContentText()!="Existing prompt")return fail("Dictation insertion cannot be undone.");
    return true;
}

} // namespace UI
