#include "app/ShortcutRegistry.h"
#include "app/TextEntryDialog.h"
#include <QKeySequenceEdit>
#include <QDialogButtonBox>
#include "pixflow/capture/CaptureOverlayWidget.h"
#include <QApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <QMenu>
#include <QPushButton>
#include <QTableWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QEventLoop>
#include <QTimer>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
static void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
int main(int argc,char** argv){
    QApplication app(argc,argv);QTemporaryDir storage;
    QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,storage.path());
    try {
        auto& registry=UI::ShortcutRegistry::instance();registry.install();QWidget window;QMenu menu(&window);QAction* action=menu.addAction("Execute");action->setShortcut(QKeySequence("Ctrl+J"));registry.bind(action,"test.execute","Test");
        registry.add("test.other","Test","Other",{QKeySequence("Ctrl+K")});
        QString error;check(!registry.setKeys("test.execute",{QKeySequence("Ctrl+K")},&error)&&!error.isEmpty(),"same context conflicts are rejected");
        check(registry.setKeys("test.execute",{QKeySequence("Ctrl+L"),QKeySequence("Alt+J"),QKeySequence("Shift+J")}),"three alternate shortcuts accepted");
        check(action->shortcuts().size()==3&&action->shortcuts()[1]==QKeySequence("Alt+J"),"QAction receives all alternate shortcuts");
        QPushButton button(&window);registry.bindWidget(&button,"test.execute");check(registry.tooltipShortcut(&button,"Ctrl+J").contains("Alt+J"),"tooltip reads live command rather than its old text");
        bool blocked=false;check(registry.translate({"Test"},QKeySequence("Ctrl+J"),&blocked).isEmpty()&&blocked,"old key stops working after reassignment");check(registry.translate({"Test"},QKeySequence("Alt+J"))==QKeySequence("Ctrl+J"),"secondary key dispatches original command");
        registry.setFavorite("test.execute",true);registry.savePreset("Рабочий");registry.reset();check(action->shortcut()==QKeySequence("Ctrl+J")&&!registry.command("test.execute")->favorite,"reset restores defaults and favorites");registry.loadPreset("Рабочий");check(action->shortcuts().size()==3&&registry.command("test.execute")->favorite,"preset restores alternatives and favorites");
        QSettings settings("PromptModifier2","PromptModifierApp");check(settings.value("shortcuts/bindings/test.execute").toStringList().size()==3,"all keys persist");
        bool styledAssignment=false,assignmentButtonsFit=false,assignmentFocusVisible=false;
        const auto keysBefore=registry.command("test.execute")->keys;
        QTimer::singleShot(0,&window,[&]{
            auto* dialog=qobject_cast<QDialog*>(app.activeModalWidget());
            styledAssignment=dialog && dialog->windowFlags().testFlag(Qt::FramelessWindowHint) && dialog->findChild<QWidget*>("DialogTitleBar") && dialog->findChildren<QKeySequenceEdit*>().size()==3 && dialog->property("designSystem")=="midnight-cyan";
            if(dialog) {
                const auto edits=dialog->findChildren<QKeySequenceEdit*>();
                auto* box=dialog->findChild<QDialogButtonBox*>();
                assignmentButtonsFit=box!=nullptr;
                if(box)for(auto* button:box->buttons())assignmentButtonsFit &= button->width()>=button->fontMetrics().horizontalAdvance(button->text())+button->iconSize().width()+28 && box->rect().contains(button->geometry());
                if(edits.size()==3) {
                    edits[1]->setFocus();app.processEvents();
                    assignmentFocusVisible=edits[1]->property("shortcutFocused").toBool() && !edits[0]->property("shortcutFocused").toBool() && edits[1]->testAttribute(Qt::WA_StyledBackground);
                    const auto review=qEnvironmentVariable("PM_UI_CAPTURE");if(!review.isEmpty())dialog->grab().save(review+"/shortcut-assignment.png");
                }
                dialog->findChild<QPushButton*>("dialogClose")->click();
            }
        });
        registry.assign("test.execute",&window);
        check(assignmentButtonsFit,"assignment button labels and icons fit without clipping");
        check(assignmentFocusVisible,"active shortcut field has an exclusive visible focus state");
        check(styledAssignment && registry.command("test.execute")->keys==keysBefore,"assignment uses shared dialog chrome and close keeps bindings");
        UI::TextEntryDialog rename("Переименовать вкладку","Название вкладки","Canvas",&window);
        rename.show();app.processEvents();
        check(rename.findChild<QWidget*>("DialogTitleBar") && rename.windowFlags().testFlag(Qt::FramelessWindowHint),"rename uses shared header");
        rename.findChild<QLineEdit*>("dialogTextInput")->setText("  Renamed canvas  ");
        QKeyEvent acceptName(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);app.sendEvent(&rename,&acceptName);
        check(rename.result()==QDialog::Accepted && rename.text()=="Renamed canvas","rename accepts trimmed text with Enter");
        registry.setFavorite("test.execute",false);
        QTimer::singleShot(0,&window,[&]{if(auto* popup=qobject_cast<QMenu*>(app.activePopupWidget())){for(auto* item:popup->actions())if(item->text().contains("Quick Favorites")){item->trigger();break;}popup->close();}});
        QMouseEvent rightClick(QEvent::MouseButtonPress,QPointF(4,4),QPointF(button.mapToGlobal(QPoint(4,4))),Qt::RightButton,Qt::RightButton,Qt::NoModifier);app.sendEvent(&button,&rightClick);
        check(registry.command("test.execute")->favorite,"right click adds button command to Favorites");
        int executed=0;QObject::connect(action,&QAction::triggered,[&]{++executed;});registry.showFavorites(&window,QPoint(20,20));app.processEvents();auto* favoriteMenu=qobject_cast<QMenu*>(app.activePopupWidget());check(favoriteMenu&&!favoriteMenu->actions().isEmpty()&&favoriteMenu->actions().first()->isEnabled(),"Favorites resolves QAction to its owning application window");favoriteMenu->actions().first()->trigger();favoriteMenu->close();check(executed==1,"Favorites executes the original action once");
        std::unique_ptr<QWidget> reference(registry.createEditor(nullptr,true));const int rows=reference->findChild<QTableWidget*>()->rowCount();registry.add("test.late","Test","Late command");registry.setFavorite("test.late",true);app.processEvents();check(reference->findChild<QTableWidget*>()->rowCount()>rows,"open help updates after registry changes");
        QuickCanvas::CaptureOverlayWidget overlay;QImage image(800,600,QImage::Format_ARGB32);image.fill(Qt::black);overlay.startCapture(image,QRect(0,0,800,600));
        check(registry.setKeys("capture.tool1",{QKeySequence("Alt+R"),QKeySequence("Shift+R")}),"screenshot tool remap accepted");
        auto* move=overlay.findChild<QPushButton*>("captureTool0");auto* rectangle=overlay.findChild<QPushButton*>("captureTool1");move->click();QKeyEvent oldKey(QEvent::KeyPress,Qt::Key_R,Qt::NoModifier);app.sendEvent(&overlay,&oldKey);check(move->isChecked(),"screenshot old tool key no longer activates");QKeyEvent newKey(QEvent::KeyPress,Qt::Key_R,Qt::AltModifier);app.sendEvent(&overlay,&newKey);check(rectangle->isChecked(),"screenshot primary replacement activates");move->click();QKeyEvent secondary(QEvent::KeyPress,Qt::Key_R,Qt::ShiftModifier);app.sendEvent(&overlay,&secondary);check(rectangle->isChecked(),"screenshot secondary key activates");
        overlay.hide();
#ifdef _WIN32
        int hubCalls=0,captureCalls=0;
        registry.add("test.globalHub","Windows","Test global HUB",{QKeySequence("Ctrl+Alt+Shift+F23")},&window,[&]{++hubCalls;},true);
        registry.add("test.globalCapture","Windows","Test global capture",{QKeySequence("Ctrl+Alt+Shift+F24")},&window,[&]{++captureCalls;},true);
        check(registry.command("test.globalHub")->error.isEmpty()&&registry.command("test.globalCapture")->error.isEmpty(),"test global hotkeys registered with Windows");
        QAbstractNativeEventFilter& native=registry;
        check(!native.nativeEventFilter("windows_dispatcher_MSG",nullptr,nullptr),"null native message ignored");
        // First native registrations in this isolated registry use IDs 0x6000/0x6001.
        MSG hubMessage{};hubMessage.message=WM_HOTKEY;hubMessage.wParam=0x6000;
        MSG captureMessage=hubMessage;captureMessage.wParam=0x6001;
        check(native.nativeEventFilter("windows_dispatcher_MSG",&hubMessage,nullptr),"HUB dispatcher hotkey accepts null result pointer");
        check(native.nativeEventFilter("windows_dispatcher_MSG",&captureMessage,nullptr),"capture dispatcher hotkey accepts null result pointer");
        check(hubCalls==0&&captureCalls==0,"global actions remain deferred outside native filter");
        app.processEvents();check(hubCalls==1&&captureCalls==1,"both global callbacks execute exactly once without a result pointer");
        qintptr result=99;check(native.nativeEventFilter("windows_generic_MSG",&hubMessage,&result)&&result==0,"window message result written when supplied");app.processEvents();
        check(PostThreadMessage(GetCurrentThreadId(),WM_HOTKEY,0x6000,0)&&PostThreadMessage(GetCurrentThreadId(),WM_HOTKEY,0x6001,0),"post hotkeys to real Windows thread dispatcher");
        QEventLoop nativeLoop;QTimer::singleShot(100,&nativeLoop,&QEventLoop::quit);nativeLoop.exec();
        check(hubCalls==3&&captureCalls==2,"real Windows dispatcher invokes both global actions without crashing");
#endif
        std::cout<<"Unified shortcuts, global Windows dispatch, alternate dispatch, conflicts, presets, persistence and live help passed\n";return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
