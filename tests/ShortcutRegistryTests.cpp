#include "app/ShortcutRegistry.h"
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
        registry.setFavorite("test.execute",false);
        QTimer::singleShot(0,&window,[&]{if(auto* popup=qobject_cast<QMenu*>(app.activePopupWidget())){for(auto* item:popup->actions())if(item->text().contains("Quick Favorites")){item->trigger();break;}popup->close();}});
        QMouseEvent rightClick(QEvent::MouseButtonPress,QPointF(4,4),QPointF(button.mapToGlobal(QPoint(4,4))),Qt::RightButton,Qt::RightButton,Qt::NoModifier);app.sendEvent(&button,&rightClick);
        check(registry.command("test.execute")->favorite,"right click adds button command to Favorites");
        int executed=0;QObject::connect(action,&QAction::triggered,[&]{++executed;});registry.showFavorites(&window,QPoint(20,20));app.processEvents();auto* favoriteMenu=qobject_cast<QMenu*>(app.activePopupWidget());check(favoriteMenu&&!favoriteMenu->actions().isEmpty()&&favoriteMenu->actions().first()->isEnabled(),"Favorites resolves QAction to its owning application window");favoriteMenu->actions().first()->trigger();favoriteMenu->close();check(executed==1,"Favorites executes the original action once");
        std::unique_ptr<QWidget> reference(registry.createEditor(nullptr,true));const int rows=reference->findChild<QTableWidget*>()->rowCount();registry.add("test.late","Test","Late command");registry.setFavorite("test.late",true);app.processEvents();check(reference->findChild<QTableWidget*>()->rowCount()>rows,"open help updates after registry changes");
        QuickCanvas::CaptureOverlayWidget overlay;QImage image(800,600,QImage::Format_ARGB32);image.fill(Qt::black);overlay.startCapture(image,QRect(0,0,800,600));
        check(registry.setKeys("capture.tool1",{QKeySequence("Alt+R"),QKeySequence("Shift+R")}),"screenshot tool remap accepted");
        auto* move=overlay.findChild<QPushButton*>("captureTool0");auto* rectangle=overlay.findChild<QPushButton*>("captureTool1");move->click();QKeyEvent oldKey(QEvent::KeyPress,Qt::Key_R,Qt::NoModifier);app.sendEvent(&overlay,&oldKey);check(move->isChecked(),"screenshot old tool key no longer activates");QKeyEvent newKey(QEvent::KeyPress,Qt::Key_R,Qt::AltModifier);app.sendEvent(&overlay,&newKey);check(rectangle->isChecked(),"screenshot primary replacement activates");move->click();QKeyEvent secondary(QEvent::KeyPress,Qt::Key_R,Qt::ShiftModifier);app.sendEvent(&overlay,&secondary);check(rectangle->isChecked(),"screenshot secondary key activates");
        overlay.hide();std::cout<<"Unified shortcuts, alternate dispatch, conflicts, presets, persistence and live help passed\n";return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
