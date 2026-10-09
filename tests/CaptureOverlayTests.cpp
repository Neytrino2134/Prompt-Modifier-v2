#include "pixflow/capture/CaptureOverlayWidget.h"
#include "pixflow/capture/CaptureHubPlacement.h"
#include <QApplication>
#include <QClipboard>
#include <QMouseEvent>
#include <QKeyEvent>
#include <memory>
#include <QMimeData>
#include <QScopeGuard>
#include <QPlainTextEdit>
#include <QMenu>
#include <QEventLoop>
#include <QTimer>
#include <QShortcut>
#include <iostream>
#include <stdexcept>
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char**argv){
    QApplication app(argc,argv);
    auto backup=std::make_unique<QMimeData>();if(const auto* source=app.clipboard()->mimeData())for(const auto& format:source->formats())backup->setData(format,source->data(format));
    const auto restore=qScopeGuard([&]{app.clipboard()->setMimeData(backup.release());});
    try{
        QuickCanvas::CaptureOverlayWidget overlay;QImage source(1600,1200,QImage::Format_ARGB32_Premultiplied);source.fill(QColor(20,40,60));source.setDevicePixelRatio(2);
        int sent=0,copied=0,cancelled=0,historySaved=0,hubRequests=0;QImage output,historyImage;
        QObject::connect(&overlay,&QuickCanvas::CaptureOverlayWidget::regionCaptured,[&](const QImage& image){++sent;output=image;});
        QObject::connect(&overlay,&QuickCanvas::CaptureOverlayWidget::regionCopied,[&](const QImage& image){++copied;output=image;});
        QObject::connect(&overlay,&QuickCanvas::CaptureOverlayWidget::captureCancelled,[&]{++cancelled;});
        QObject::connect(&overlay,&QuickCanvas::CaptureOverlayWidget::clipboardHistoryRequested,[&](const QImage& image){++historySaved;historyImage=image;});
        QObject::connect(&overlay,&QuickCanvas::CaptureOverlayWidget::clipboardHubRequested,[&]{++hubRequests;});
        const QRect desktop(-1200,-200,1200,900);
        const auto rightHub=QuickCanvas::captureHubGeometry(QRect(-1150,-150,300,400),desktop,QSize(420,540));
        check(desktop.contains(rightHub) && rightHub.left()==-838,"mini HUB right placement handles negative monitor origin");
        const auto leftHub=QuickCanvas::captureHubGeometry(QRect(-500,-100,470,650),desktop,QSize(420,540));
        check(desktop.contains(leftHub) && leftHub.right()==-513,"mini HUB falls back to left");
        const QRect large(-1190,-190,1180,870);
        const auto insideHub=QuickCanvas::captureHubGeometry(large,desktop,QSize(420,540));
        check(large.contains(insideHub) && desktop.contains(insideHub),"mini HUB stays inside large selection");
        const QRect fullFrame(0,0,800,600),largeToolbar(300,0,500,102);
        const auto compactInside=QuickCanvas::captureHubGeometry(fullFrame,fullFrame,QSize(420,540),largeToolbar);
        check(fullFrame.contains(compactInside) && !compactInside.intersects(largeToolbar) && compactInside.height()>=300,"inside HUB avoids screenshot toolbar and remains usable");
        for(const QRect available:{QRect(-800,-200,800,600),QRect(0,0,1280,720)}) {
            for(const QRect relative:{QRect(0,0,800,600),QRect(10,10,200,140),QRect(620,410,170,180),QRect(200,100,580,490)}) {
                const auto frame=relative.translated(available.topLeft()).intersected(available);
                const auto panels=QuickCanvas::capturePanelGeometry(frame,available,QSize(162,40),QSize(108,380));
                check(available.contains(panels.actions) && available.contains(panels.drawing) && !panels.actions.intersects(panels.drawing),"edge panel geometry overlaps or goes off screen");
                const auto hub=QuickCanvas::captureHubGeometry(frame,available,QSize(420,540),panels.actions,panels.drawing);
                check(available.contains(hub) && !hub.intersects(panels.actions) && !hub.intersects(panels.drawing),"HUB geometry overlaps split panels near monitor edges");
            }
        }
        overlay.startCapture(source,QRect(-800,0,800,600));app.processEvents();
        auto settle=[&](int milliseconds){QEventLoop loop;QTimer::singleShot(milliseconds,&loop,&QEventLoop::quit);loop.exec();};
        auto drag=[&](QPoint from,QPoint to){
            QMouseEvent press(QEvent::MouseButtonPress,QPointF(from),QPointF(overlay.mapToGlobal(from)),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);app.sendEvent(&overlay,&press);
            QMouseEvent move(QEvent::MouseMove,QPointF(to),QPointF(overlay.mapToGlobal(to)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);app.sendEvent(&overlay,&move);
            if(overlay.selection().topLeft()==QPoint(100,100) && to==QPoint(400,300)) {
                const auto preview=overlay.grab().toImage();const qreal ratio=preview.devicePixelRatio();
                const auto pixel=preview.pixelColor(qRound(482*ratio),qRound(441*ratio));
                check(pixel.green()>80 && pixel.blue()>100,"Magnifier disappeared while dragging the capture selection");
            }
            QMouseEvent release(QEvent::MouseButtonRelease,QPointF(to),QPointF(overlay.mapToGlobal(to)),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);app.sendEvent(&overlay,&release);settle(350);
        };
        auto button=[&](QString name){auto* b=overlay.findChild<QPushButton*>(name);check(b!=nullptr,"toolbar action missing");return b;};
        drag({100,100},{400,300});check(overlay.isVisible()&&sent==0&&copied==0,"release must keep editable capture open");
        const auto selected=overlay.selection();check(selected==QRect(QPoint(100,100),QPoint(400,300)),"selection bounds");
        check(overlay.resultImage().size()==QSize(selected.width()*2,selected.height()*2),"original HiDPI capture resolution");
        check(overlay.resultImage().pixelColor(0,0)==QColor(20,40,60),"selection border not exported");
        check(button("captureTool0")->cursor().shape()==Qt::PointingHandCursor && overlay.findChild<QPushButton*>("captureColor")->cursor().shape()==Qt::PointingHandCursor,"toolbar controls use pointing cursor");
        auto* actionsPanel=overlay.findChild<QWidget*>("captureToolbar");auto* drawingPanel=overlay.findChild<QWidget*>("captureDrawingToolbar");
        check(actionsPanel && drawingPanel && actionsPanel->isVisible() && drawingPanel->isVisible(),"split screenshot panels visible");
        check(actionsPanel->isAncestorOf(button("captureCopy")) && drawingPanel->isAncestorOf(button("captureTool1")),"actions and drawing tools have separate panels");
        check(drawingPanel->geometry().right()<overlay.selection().left() && !drawingPanel->geometry().intersects(actionsPanel->geometry()),"drawing column beside frame does not overlap bottom actions");
        check(button("captureTool2")->y()>button("captureTool1")->y(),"drawing buttons arranged vertically");
        check(drawingPanel->width()<=44 && button("captureColor")->text().isEmpty() && button("captureStrokeWidth")->text().isEmpty() && button("captureTextSize")->isVisible() && !button("captureTextSize")->isEnabled(),"compact icon option buttons and disabled visible text size");
        QWidget companion;companion.setWindowFlag(Qt::FramelessWindowHint);companion.setMinimumSize(320,300);companion.resize(420,540);overlay.attachClipboardHub(&companion);app.processEvents();
        auto checkCompanion=[&]{
            const QRect globalActions(actionsPanel->mapToGlobal(QPoint()),actionsPanel->size()),globalDrawing(drawingPanel->mapToGlobal(QPoint()),drawingPanel->size());
            check(companion.isVisible() && overlay.geometry().contains(companion.geometry()) && !companion.geometry().intersects(globalActions) && !companion.geometry().intersects(globalDrawing),"HUB and both tool panels remain on screen without overlap");
        };
        checkCompanion();
        QMouseEvent movingPress(QEvent::MouseButtonPress,QPointF(200,200),QPointF(overlay.mapToGlobal(QPoint(200,200))),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);app.sendEvent(&overlay,&movingPress);
        const auto oldHubPosition=companion.geometry(),oldDrawingPosition=drawingPanel->geometry(),oldActionsPosition=actionsPanel->geometry();
        settle(55);check(overlay.property("capturePanelOpacity").toReal()>0 && overlay.property("capturePanelOpacity").toReal()<1,"panels fade out through intermediate opacity");
        settle(120);check(!companion.isVisible(),"HUB hidden after fade during frame move");
        QMouseEvent movingMove(QEvent::MouseMove,QPointF(240,220),QPointF(overlay.mapToGlobal(QPoint(240,220))),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);app.sendEvent(&overlay,&movingMove);
        check(!companion.isVisible() && companion.geometry()==oldHubPosition && drawingPanel->geometry()==oldDrawingPosition && actionsPanel->geometry()==oldActionsPosition,"panels stay in original places during frame drag");
        const auto noLoupe=overlay.grab().toImage();const auto probe=overlay.magnifierRect().center();const qreal probeDpr=noLoupe.devicePixelRatio();
        check(noLoupe.pixelColor(qRound(probe.x()*probeDpr),qRound(probe.y()*probeDpr))!=QColor("#00d2ff"),"moving existing selection must not paint magnifier crosshair");
        QMouseEvent movingRelease(QEvent::MouseButtonRelease,QPointF(240,220),QPointF(overlay.mapToGlobal(QPoint(240,220))),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);app.sendEvent(&overlay,&movingRelease);
        settle(55);check(overlay.property("capturePanelOpacity").toReal()>0 && overlay.property("capturePanelOpacity").toReal()<1,"panels fade in after hidden relocation");settle(170);checkCompanion();
check(overlay.selection().topLeft()==QPoint(140,120),"move frame by interior");
        button("captureUndo")->click();check(overlay.selection()==selected,"undo pan");button("captureRedo")->click();const auto moved=overlay.selection();
        checkCompanion();
        drag({moved.right(),moved.center().y()},{moved.right()+80,moved.center().y()});check(overlay.selection().width()==moved.width()+80,"resize edge");
        button("captureUndo")->click();check(overlay.selection()==moved,"undo resize");button("captureRedo")->click();
        checkCompanion();button("captureTool1")->click();
        const auto panelBeforeDrawing=drawingPanel->geometry(),hubBeforeDrawing=companion.geometry();
        const QPoint drawPoint=overlay.selection().topLeft()+QPoint(20,20);
        QMouseEvent drawingPress(QEvent::MouseButtonPress,QPointF(drawPoint),QPointF(overlay.mapToGlobal(drawPoint)),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);app.sendEvent(&overlay,&drawingPress);
        check(companion.isVisible() && actionsPanel->isVisible() && drawingPanel->isVisible() && companion.geometry()==hubBeforeDrawing && drawingPanel->geometry()==panelBeforeDrawing,"drawing gesture keeps all panels stationary and visible");
        QMouseEvent drawingRelease(QEvent::MouseButtonRelease,QPointF(drawPoint),QPointF(overlay.mapToGlobal(drawPoint)),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);app.sendEvent(&overlay,&drawingRelease);companion.hide();
        for(int tool=1;tool<=4;++tool){
            const auto before=overlay.resultImage();button("captureTool"+QString::number(tool))->click();const auto origin=overlay.selection().topLeft();drag(origin+QPoint(25,30),origin+QPoint(230,110));const auto after=overlay.resultImage();
            check(actionsPanel->isVisible() && drawingPanel->isVisible() && overlay.property("capturePanelOpacity").toReal()>0.99,"drawing keeps panels visible");
            check(after!=before,"annotation tool changes pixels");button("captureUndo")->click();check(overlay.resultImage()==before,"annotation undo original pixels");button("captureRedo")->click();check(overlay.resultImage()==after,"annotation redo pixels");
        }
        auto* focusedControl=overlay.findChild<QPushButton*>("captureStrokeWidth");
        focusedControl->setFocus();
        const auto annotatedBeforeUndo=overlay.resultImage();
        QKeyEvent overrideUndo(QEvent::ShortcutOverride,Qt::Key_Z,Qt::ControlModifier);overrideUndo.ignore();app.sendEvent(focusedControl,&overrideUndo);
        check(overrideUndo.isAccepted(),"capture undo overrides application shortcut while toolbar has focus");
        QKeyEvent childUndo(QEvent::KeyPress,Qt::Key_Z,Qt::ControlModifier);app.sendEvent(focusedControl,&childUndo);
        check(overlay.resultImage()!=annotatedBeforeUndo,"Ctrl Z works from focused toolbar control");
        QKeyEvent childRedo(QEvent::KeyPress,Qt::Key_Y,Qt::ControlModifier);app.sendEvent(focusedControl,&childRedo);
        check(overlay.resultImage()==annotatedBeforeUndo,"Ctrl Y restores annotation from focused toolbar control");
        check(button("captureTool4")->size()==QSize(28,28),"compact screenshot tool size");
        const auto beforeText=overlay.resultImage();
        QKeyEvent textTool(QEvent::KeyPress,Qt::Key_T,Qt::NoModifier);app.sendEvent(&overlay,&textTool);
        check(button("captureTool5")->isChecked() && !button("captureTool5")->icon().isNull(),"text tool hotkey and vector icon");
        overlay.findChild<QPushButton*>("captureColor")->menu()->actions()[3]->trigger();
        auto* textSize=overlay.findChild<QPushButton*>("captureTextSize");check(textSize && textSize->isVisible() && textSize->isEnabled(),"text size control visible and enabled for text");textSize->menu()->actions()[3]->trigger();
        const auto anchor=overlay.selection().topLeft()+QPoint(30,35);
        drag(anchor+QPoint(240,90),anchor);
        auto* editor=overlay.findChild<QPlainTextEdit*>("captureTextEditor");
        check(editor && editor->isVisible() && overlay.selection().contains(editor->geometry()),"inline text field stays inside screenshot");
        check(editor->geometry()==QRect(anchor,QSize(240,90)),"reverse drag defines text box position and size");
        check(editor->lineWrapMode()==QPlainTextEdit::WidgetWidth,"text wraps inside dragged box");
        for(auto* key:overlay.findChildren<QShortcut*>())check(!key->isEnabled(),"capture shortcuts suspended during text editing");
        editor->insertPlainText(QString::fromUtf8("Быстрый текст"));
        QKeyEvent newline(QEvent::KeyPress,Qt::Key_Return,Qt::ShiftModifier);app.sendEvent(editor,&newline);editor->insertPlainText("Second line");
        check(editor->toPlainText().contains('\n'),"Shift Enter creates multiline text");
        editor->selectAll();QKeyEvent copyText(QEvent::KeyPress,Qt::Key_C,Qt::ControlModifier);app.sendEvent(editor,&copyText);
        check(app.clipboard()->text().contains("Second line") && copied==0 && overlay.isVisible(),"Ctrl C copies text without completing capture");
        QKeyEvent commit(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);app.sendEvent(editor,&commit);
        const auto withText=overlay.resultImage();check(!editor->isVisible() && withText!=beforeText && sent==0,"Enter commits text without sending capture");
        for(auto* key:overlay.findChildren<QShortcut*>())check(key->isEnabled(),"capture shortcuts restored after text editing");
        int whitePixels=0;for(int y=0;y<withText.height();++y)for(int x=0;x<withText.width();++x)if(withText.pixelColor(x,y)==QColor(Qt::white))++whitePixels;
        check(whitePixels>20,"text uses selected color at original HiDPI resolution");
        button("captureUndo")->click();check(overlay.resultImage()==beforeText,"text annotation undo");button("captureRedo")->click();check(overlay.resultImage()==withText,"text annotation redo");
        drag(anchor,anchor);editor->insertPlainText("Discard this");QKeyEvent discard(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);app.sendEvent(editor,&discard);
        check(!editor->isVisible() && overlay.isVisible() && overlay.resultImage()==withText,"Esc cancels draft without cancelling screenshot");
        const auto exportAnchor=anchor+QPoint(0,100);
        drag(exportAnchor,exportAnchor);check(editor->isVisible(),"pending text editor reopened");editor->insertPlainText("Pending export");
        check(editor->toPlainText()=="Pending export","pending text contents");
        const auto clipboardBeforeHistory=app.clipboard()->text();
        button("captureHistory")->click();
        check(historySaved==1 && historyImage==overlay.resultImage() && overlay.isVisible() && !editor->isVisible() && sent==0 && copied==0,"history action commits annotations and keeps screenshot editor open");
        check(historyImage!=withText && historyImage.size()==overlay.resultImage().size(),"history uses pending text and original pixel size");
        check(app.clipboard()->text()==clipboardBeforeHistory,"direct history action does not overwrite system clipboard");
        button("captureClipboardHub")->click();check(hubRequests==1 && overlay.isVisible(),"HUB action keeps screenshot open");
        button("captureCopy")->click();const auto annotated=overlay.resultImage();check(annotated!=withText,"copy commits pending text");check(!overlay.isVisible()&&copied==1&&sent==0&&output==annotated,"copy route distinct from canvas");check(app.clipboard()->image()==annotated,"edited pixels copied to clipboard");
        overlay.startCapture(source,QRect(0,0,800,600));drag({30,40},{300,250});const auto result=overlay.resultImage();button("captureSend")->click();check(sent==1&&copied==1&&output==result&&!overlay.isVisible(),"canvas route explicit");
        overlay.startCapture(source,QRect(0,0,800,600));drag({50,50},{150,120});button("captureCancel")->click();check(cancelled==1&&sent==1,"cancel does not send");
        overlay.startCapture(source,QRect(0,0,800,600));drag({20,20},{100,100});button("captureUndo")->click();check(overlay.selection().isEmpty(),"initial selection undo");
        QKeyEvent redo(QEvent::KeyPress,Qt::Key_Y,Qt::ControlModifier);app.sendEvent(&overlay,&redo);check(!overlay.selection().isEmpty(),"keyboard redo selection");
        drag({25,25},{400,200});check(overlay.selection().left()>=0&&overlay.selection().right()<800,"resize clamped to screenshot");
        // Initial selection in all directions, including reverse drag and screen
        // edges: inspect the geometry before release while the magnifier is visible.
        for(const auto& points:QVector<QPair<QPoint,QPoint>>{
                {{720,480},{100,100}},{{100,100},{720,480}},
                {{720,100},{100,480}},{{100,480},{720,100}},
                {{500,350},{5,5}},{{100,100},{795,595}}}) {
            overlay.startCapture(source,QRect(0,0,800,600));app.processEvents();
            QMouseEvent press(QEvent::MouseButtonPress,QPointF(points.first),QPointF(overlay.mapToGlobal(points.first)),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);app.sendEvent(&overlay,&press);
            QMouseEvent move(QEvent::MouseMove,QPointF(points.second),QPointF(overlay.mapToGlobal(points.second)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);app.sendEvent(&overlay,&move);
            const auto loupe=overlay.magnifierRect();
            check(overlay.rect().contains(loupe),"magnifier outside capture screen");
            check(!loupe.intersects(overlay.selection().adjusted(-8,-8,8,8)),"magnifier overlaps selection during reverse or edge drag");
            const auto preview=overlay.grab().toImage();const auto ratio=preview.devicePixelRatio();
            const auto cross=preview.pixelColor(qRound(loupe.center().x()*ratio),qRound((loupe.top()+15)*ratio));
            check(cross.green()>80 && cross.blue()>100,"adaptive magnifier not painted at chosen location");
            QMouseEvent release(QEvent::MouseButtonRelease,QPointF(points.second),QPointF(overlay.mapToGlobal(points.second)),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);app.sendEvent(&overlay,&release);app.processEvents();
            auto* drawing=overlay.findChild<QWidget*>("captureDrawingToolbar");
            auto* toolbar=overlay.findChild<QWidget*>("captureToolbar");
            check(drawing && drawing->isVisible() && overlay.rect().contains(drawing->geometry()) && !drawing->geometry().intersects(toolbar->geometry()),"split panels overlap or leave screen near selection edges");
            check(toolbar && toolbar->isVisible() && overlay.rect().contains(toolbar->geometry()),"capture toolbar outside screen");
            if(overlay.selection().right()+1>=toolbar->width())
                check(toolbar->geometry().right()==overlay.selection().right(),"capture toolbar not aligned to right selection edge");
        }
        std::cout<<"PASS capture adjustment, annotations, Undo/Redo, original DPR, copy/send/cancel/history and HUB placement routes\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
