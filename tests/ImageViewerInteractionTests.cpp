#include "app/ImageViewerModal.h"
#include <QApplication>
#include <QClipboard>
#include <QSettings>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

static void check(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
static bool near(QPointF a,QPointF b) { return QLineF(a,b).length()<0.01; }
static void wheel(QWidget* w,QPointF p,Qt::KeyboardModifiers mods) {
    QWheelEvent event(p,w->mapToGlobal(p.toPoint()),QPoint(),QPoint(0,120),Qt::NoButton,mods,Qt::NoScrollPhase,false);
    QApplication::sendEvent(w,&event);
}
static void drag(QWidget* w,QPointF from,QPointF to) {
    QMouseEvent press(QEvent::MouseButtonPress,from,w->mapToGlobal(from.toPoint()),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(w,&press);
    QMouseEvent move(QEvent::MouseMove,to,w->mapToGlobal(to.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(w,&move);
    QMouseEvent release(QEvent::MouseButtonRelease,to,w->mapToGlobal(to.toPoint()),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(w,&release);
}
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    QTemporaryDir temp;
    // Tests must never overwrite the user's remembered viewer geometry.
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
    app.setOrganizationName("PromptModifierViewerTests"); app.setApplicationName("Viewer");
    try {
        QImage image(4096,2048,QImage::Format_ARGB32); image.fill(QColor("#369acf"));
        const QString path=temp.filePath("landscape.png"); check(image.save(path),"fixture save");
        QImage portrait(600,2400,QImage::Format_ARGB32); portrait.fill(Qt::red);
        const QString path2=temp.filePath("portrait.png"); check(portrait.save(path2),"portrait fixture");
        UI::ImageViewerModal viewer(QStringList{path,path2});
        viewer.setAttribute(Qt::WA_DeleteOnClose,false);
        viewer.resize(800,600); viewer.move(100,100); viewer.show(); app.processEvents();
        auto* canvas=static_cast<UI::ImageViewerCanvas*>(viewer.findChild<QWidget*>("imageViewerCanvas"));
        auto* slider=viewer.findChild<QSlider*>("viewerZoom");
        check(canvas && slider,"controls exist");
        auto fits=[&] {
            check(canvas->rect().contains(canvas->imageRect().toAlignedRect()),"image fits viewport");
            check(near(canvas->imageRect().center(),QPointF(canvas->width()/2.0,canvas->height()/2.0)),"fit centered");
        };
        fits();
        const QPointF cursor(150,180); const QPointF source=canvas->imagePoint(cursor); double zoom=canvas->zoom();
        wheel(canvas,cursor,Qt::NoModifier);
        check(canvas->zoom()>zoom && near(source,canvas->imagePoint(cursor)),"wheel zoom cursor anchor");
        QPointF offset=canvas->imageRect().topLeft(); zoom=canvas->zoom();
        wheel(canvas,cursor,Qt::ControlModifier);
        check(near(canvas->imageRect().topLeft(),offset+QPointF(48,0)) && canvas->zoom()==zoom,"ctrl horizontal only");
        offset=canvas->imageRect().topLeft(); wheel(canvas,cursor,Qt::AltModifier);
        check(near(canvas->imageRect().topLeft(),offset+QPointF(0,48)) && canvas->zoom()==zoom,"alt vertical only");
        offset=canvas->imageRect().topLeft(); drag(canvas,cursor,cursor+QPointF(37,21));
        check(near(canvas->imageRect().topLeft(),offset+QPointF(37,21)),"hand pan");
        const QPointF center=canvas->imageRect().center(); slider->setValue(200);
        check(canvas->zoom()==2 && near(center,canvas->imageRect().center()),"slider image center anchor");
        viewer.findChild<QPushButton*>("viewerMagnifier")->click();
        const QPointF contact=canvas->imagePoint(cursor); zoom=canvas->zoom();
        drag(canvas,cursor,cursor+QPointF(80,0));
        check(canvas->zoom()>zoom && near(contact,canvas->imagePoint(cursor)),"dolly right zoom contact anchor");
        zoom=canvas->zoom(); drag(canvas,cursor,cursor-QPointF(80,0));
        check(canvas->zoom()<zoom && near(contact,canvas->imagePoint(cursor)),"dolly left zoom contact anchor");
        check(!viewer.findChild<QPushButton*>("viewerSave")->icon().isNull(),"save vector icon");
        viewer.findChild<QPushButton*>("viewerCopy")->click();
        check(app.clipboard()->image().size()==image.size(),"copy retains original pixels");
        QMetaObject::invokeMethod(&viewer,"onNextImage"); app.processEvents(); fits();
        viewer.resize(640,480); app.processEvents(); fits();
        check(viewer.size()==QSize(640,480),"toolbar fits minimum window width");
        if (argc>1) check(viewer.grab().save(QString::fromLocal8Bit(argv[1])),"QA snapshot save");
        viewer.resize(720,560); viewer.move(30,40); app.processEvents();
        const QRect geometry=viewer.geometry(); viewer.close(); app.processEvents();
        UI::ImageViewerModal reopened(path); reopened.setAttribute(Qt::WA_DeleteOnClose,false);
        reopened.show(); app.processEvents();
        check(reopened.geometry()==geometry,"window geometry restored");
        auto* newCanvas=static_cast<UI::ImageViewerCanvas*>(reopened.findChild<QWidget*>("imageViewerCanvas"));
        check(newCanvas->rect().contains(newCanvas->imageRect().toAlignedRect()),"reopening fits restored viewport");
        reopened.close();
        std::cout<<"Image viewer fit, anchors, tools, modifiers, original copy and geometry passed\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
