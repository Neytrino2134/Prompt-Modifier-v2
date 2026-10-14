#include "app/NotificationCenter.h"
#include "services/StoragePaths.h"
#include <QApplication>
#include <QTemporaryDir>
#include <QEventLoop>
#include <iostream>
#include <stdexcept>
static void check(bool value,const char* message) {if(!value) throw std::runtime_error(message);}
static void wait(int ms) { QEventLoop loop; QTimer::singleShot(ms,&loop,&QEventLoop::quit); loop.exec(); }
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    try {
        QTemporaryDir temp;
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.filePath("settings"));
        QSettings settings(QSettings::IniFormat,QSettings::UserScope,"PromptModifier2","PromptModifierApp");
        settings.setValue("storage/root_directory",temp.filePath("storage"));
        QWidget canvas;canvas.resize(1000,800);canvas.show();
        QString opened;
        UI::NotificationCenter center(&canvas,[&](const QString& folder){opened=folder;});center.setTopOffset(140);
        // Hold the foreground scenario deterministic while testing rendering.
        // Native process exits under CTest can otherwise steal Windows focus.
        QTimer foregroundFixture;
        foregroundFixture.setInterval(5);
        QObject::connect(&foregroundFixture,&QTimer::timeout,[&]{if(!canvas.isActiveWindow())QApplication::setActiveWindow(&canvas);});
        foregroundFixture.start();
        canvas.activateWindow();wait(50);
        check(center.isWindow() && center.testAttribute(Qt::WA_TranslucentBackground),"independent translucent compositing layer");
        auto checkCleared=[&](QFrame* card) {
            const auto image=center.grab().toImage();
            const QPoint pos=card->mapTo(&center,QPoint());
            const int y=std::clamp(pos.y()+card->height()/2,0,image.height()-1);
            for(int x=0;x<std::min(image.width(),std::max(0,pos.x()-2));++x)
                check(image.pixelColor(x,y).alpha()==0,"old card position must be fully transparent");
            check(image.pixelColor(0,image.height()-1).alpha()==0,"rounded/exposed alpha region is cleared");
        };
        center.showNotification("Animation compositing regression");
        auto* animated=center.findChild<QFrame*>("toastCard");
        check(animated!=nullptr,"isolated notification preferences must create the first card");
        int enteringFrames=0;
        for(int i=0;i<24;++i) {wait(8);checkCleared(animated);if(static_cast<UI::NotificationRevealEffect*>(animated->graphicsEffect())->progress()>0.05 && static_cast<UI::NotificationRevealEffect*>(animated->graphicsEffect())->progress()<0.99)++enteringFrames;}
        check(enteringFrames>1,"zoom/fade entry retains intermediate frames");wait(200);
        check(animated->x()==0,"entry keeps its reserved stack position");
        center.findChild<QPushButton*>("toastClose")->click();
        int leavingFrames=0;
        for(int i=0;i<16;++i) {wait(8);checkCleared(animated);if(static_cast<UI::NotificationRevealEffect*>(animated->graphicsEffect())->progress()>0.05 && static_cast<UI::NotificationRevealEffect*>(animated->graphicsEffect())->progress()<0.99)++leavingFrames;}
        check(leavingFrames>1,"zoom/fade exit retains intermediate frames");wait(180);
        check(!center.isVisible(),"completed exit removes layer");
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        canvas.activateWindow();wait(50);
        center.showNotification("First stacked notification with a long message that wraps onto multiple lines");
        center.showNotification("Second stacked notification");
        center.showNotification("Third stacked notification");
        wait(400);
        const auto stacked=center.findChildren<QFrame*>("toastCard");
        for (int i=1;i<stacked.size();++i)
            check(stacked[i]->mapTo(&center,QPoint()).y()>=stacked[i-1]->mapTo(&center,QPoint()).y()+stacked[i-1]->height()+8,"notification slots must not overlap");
        for(auto* close:center.findChildren<QPushButton*>("toastClose"))close->click();
        wait(300);
        center.showNotification("Automatic glass exit regression","info",{},360);
        QPointer<UI::GlassPanel> autoCard=dynamic_cast<UI::GlassPanel*>(center.findChild<QFrame*>("toastCard"));
        check(!autoCard.isNull(),"glass card exists");
        autoCard->setGlassEnabled(true);
        QImage glassImage(autoCard->size(),QImage::Format_ARGB32_Premultiplied);
        glassImage.fill(QColor(45,65,90)); autoCard->setBackdrop(glassImage);
        int autoExitFrames=0;
        // CTest's preceding native processes can deliver a delayed foreground
        // transition on Windows. Keep the animation fixture explicitly active;
        // deactivation behavior is exercised separately below.
        for(int i=0;i<100 && autoCard;++i) {
            if(!canvas.isActiveWindow())QApplication::setActiveWindow(&canvas);
            wait(8);
            if(autoCard && center.isVisible()) {
                autoCard->setAttribute(Qt::WA_UnderMouse,false);
                checkCleared(autoCard);
                if(autoCard->objectName()=="toastClosingCard" && static_cast<UI::NotificationRevealEffect*>(autoCard->graphicsEffect())->progress()<0.99) ++autoExitFrames;
            }
        }
        check(autoExitFrames>1 && !center.isVisible(),"automatic glass exit clears intermediate frames and completes");
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        canvas.activateWindow();wait(50);
        QFile file(temp.filePath("original.png"));check(file.open(QIODevice::WriteOnly),"source open");file.write("original bytes");file.close();
        const auto saved=Services::StoragePaths::copyFile(file.fileName(),Services::StoragePaths::Category::Images);
        check(!saved.isEmpty(),"export success");app.processEvents();wait(20);
        check(center.count()==1 && center.isVisible(),"file event creates visible notification");
        check(canvas.mapFromGlobal(center.pos()).x()+center.width()+16==canvas.width() && canvas.mapFromGlobal(center.pos()).y()==140,"top-right canvas positioning");
        auto* open=center.findChild<QPushButton*>("toastOpenFolder");check(open && open->cursor().shape()==Qt::PointingHandCursor,"folder action exists");
        open->click();check(opened==QFileInfo(saved).absolutePath(),"exact saved folder opened");
        Services::Notifications::fileSaved(saved,"Файл успешно скачан");app.processEvents();check(center.count()==1,"duplicate event coalesced");
        canvas.resize(700,800);app.processEvents();check(canvas.mapFromGlobal(center.pos()).x()+center.width()+16==canvas.width(),"resize preserves anchor");
        center.findChild<QPushButton*>("toastClose")->click();check(center.count()==0 && center.isVisible(),"dismiss starts exit animation"); wait(330); check(!center.isVisible(),"dismiss hides after animation");
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        for(int i=0;i<7;++i)center.showNotification(QString::number(i));check(center.count()==4,"bounded stack");
        while(center.count()) {center.findChild<QPushButton*>("toastClose")->click();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);}
        center.showNotification("timer", "info", {}, 200);
        auto* card=center.findChild<QFrame*>("toastCard");card->setAttribute(Qt::WA_UnderMouse,true);
        wait(500);check(center.count()==1,"hover pauses expiry");card->setAttribute(Qt::WA_UnderMouse,false);
        wait(1400);check(center.count()==0 && !center.isVisible(),"automatic expiry");
        Services::Notifications::post("Ошибка генерации","error");app.processEvents();check(center.count()==1,"generation/error events delivered");
        foregroundFixture.stop();
        QWidget otherWindow;otherWindow.resize(900,700);otherWindow.show();otherWindow.activateWindow();wait(200);QApplication::setActiveWindow(&otherWindow);wait(10);
        check(!canvas.isActiveWindow() && !center.isVisible(),"notifications must hide behind another window");
        center.showNotification("Background completion","success",{},10000);
        center.showNotification("Background completion","success",{},10000);
        check(center.count()==2 && !center.isVisible(),"new and duplicate notifications must not surface above another window");
        canvas.showMinimized();wait(50);
        check(canvas.isVisible() && canvas.isMinimized() && !center.isVisible(),"minimized owner must hide its notification layer");
        center.showNotification("Minimized completion","success",{},10000);
        check(!center.isVisible(),"notifications created while minimized stay hidden");
        canvas.showNormal();canvas.activateWindow();wait(200);QApplication::setActiveWindow(&canvas);wait(10);
        check(canvas.isActiveWindow() && center.isVisible(),"returning to canvas restores pending notifications");
        canvas.hide();wait(30);center.showNotification("Hidden completion","info",{},10000);
        check(!center.isVisible(),"hidden or tray owner cannot surface notifications");
        canvas.show();canvas.activateWindow();wait(200);QApplication::setActiveWindow(&canvas);wait(10);
        check(center.isVisible(),"showing active canvas restores notification layer");
        canvas.resize(400,180);app.processEvents();
        check(canvas.rect().contains(QRect(canvas.mapFromGlobal(center.pos()),center.size())),"notification stack must be clipped inside canvas bounds");
        canvas.resize(1000,800);canvas.activateWindow();QApplication::setActiveWindow(&canvas);wait(30);
        UI::NotificationCenter gpu(&canvas);gpu.setTopOffset(140);gpu.setGpuEnabled(true);
        gpu.showNotification("GPU first message");gpu.showNotification("GPU second message");
        wait(100);
        auto gpuFrames=gpu.gpuOverlays();
        check(!gpu.isVisible() && gpuFrames.size()==2,"GPU mode has no visible Qt compositing window");
        check(gpuFrames[0].opacity>0 && gpuFrames[0].opacity<1 && gpuFrames[0].scale<1,"GPU animation exposes intermediate opacity and scale");
        wait(300);gpuFrames=gpu.gpuOverlays();
        check(gpuFrames[1].rect.y>=gpuFrames[0].rect.bottom()+8,"GPU cards reserve nonoverlapping slots");
        bool hasText=false;
        for(int y=0;y<gpuFrames[0].content.height();++y)for(int x=0;x<gpuFrames[0].content.width();++x)
            hasText|=gpuFrames[0].content.pixelColor(x,y).alpha()>0;
        check(hasText,"GPU content texture contains text and controls");
        const auto cachedKey=gpuFrames[0].content.cacheKey();
        check(gpu.gpuOverlays()[0].content.cacheKey()==cachedKey,"animation does not rerasterize text each frame");
        auto* gpuClose=gpu.findChild<QPushButton*>("toastClose");
        check(int(gpuFrames[0].rect.right())==canvas.width()-16 && int(gpuFrames[0].rect.y)==140,"GPU stack anchors to top right of canvas");
        canvas.move(canvas.pos()+QPoint(95,65));canvas.resize(1100,850);app.processEvents();
        gpuFrames=gpu.gpuOverlays();
        check(int(gpuFrames[0].rect.right())==canvas.width()-16 && int(gpuFrames[0].rect.y)==140,"window movement and resize preserve GPU corner anchoring");
        canvas.showMaximized();wait(80);QApplication::setActiveWindow(&canvas);
        gpuFrames=gpu.gpuOverlays();
        check(int(gpuFrames[0].rect.right())==canvas.width()-16 && int(gpuFrames[0].rect.y)==140,"maximized GPU stack keeps corner anchor");
        canvas.showNormal();wait(80);QApplication::setActiveWindow(&canvas);
        gpuFrames=gpu.gpuOverlays();
        check(int(gpuFrames[0].rect.right())==canvas.width()-16,"restored GPU stack keeps corner anchor");
        const QPoint buttonPosition=gpuClose->mapTo(gpuClose->parentWidget(),gpuClose->rect().center());
        const QPoint global=canvas.mapToGlobal(QPoint(int(gpuFrames[0].rect.x),int(gpuFrames[0].rect.y))+buttonPosition);
        QMouseEvent press(QEvent::MouseButtonPress,QPointF(canvas.mapFromGlobal(global)),QPointF(global),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(&canvas,&press);
        QMouseEvent release(QEvent::MouseButtonRelease,QPointF(canvas.mapFromGlobal(global)),QPointF(global),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QCoreApplication::sendEvent(&canvas,&release);
        check(gpu.count()==1,"GPU control hit testing dismisses the correct card");
        const float oldStackY=gpuFrames[1].rect.y;
        wait(300);check(gpu.gpuOverlays().size()==1,"GPU exit removes the completed card");
        const float movingY=gpu.gpuOverlays()[0].rect.y;
        check(movingY>140 && movingY<oldStackY,"remaining GPU card slides upward through intermediate positions");
        wait(100);check(gpu.gpuOverlays()[0].rect.y<movingY,"GPU stack movement continues smoothly upward");
        wait(300);check(int(gpu.gpuOverlays()[0].rect.y)==140,"GPU stack movement settles at top anchor");
        UI::NotificationPreferences::set(false,1);
        check(center.count()==0 && gpu.count()==0,"muting clears active notification stacks");
        gpu.showNotification("Muted event");check(gpu.count()==0,"muted notifications are suppressed");
        UI::NotificationPreferences::set(true,1);
        gpu.showNotification("One-second notification");check(gpu.count()==1,"unmuting restores notifications");
        wait(1500);check(gpu.count()==0 && gpu.gpuOverlays().empty(),"configured seconds control popup lifetime");
        UI::NotificationPreferences::set(true,6);
        std::cout<<"PASS: file notification, exact folder action, anchoring, deduplication, bounded stack, dismiss, hover and expiry\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<"\n";return 1;}
}
