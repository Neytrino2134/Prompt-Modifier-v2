#include "app/GlassSurfaceEffect.h"
#include <QApplication>
#include <QPushButton>
#include <QMenu>
#include <cassert>
#include <iostream>
#include <cmath>
#include "rendering/PresentedFrameStatistics.h"
int main(int argc, char** argv) {
    Rendering::PresentedFrameStatistics frames;
    for (int i=1;i<=83;++i) frames.record(std::int64_t(i)*1000000000/165);
    assert(std::abs(frames.fps-165)<0.01f);
    frames.reset(0);
    for (int i=1;i<=120;++i) frames.record(std::int64_t(i)*1000000000/240);
    assert(std::abs(frames.fps-240)<0.01f); // not capped at 60 or at the current display
    frames.reset(0);
    for (int i=1;i<=50;++i) frames.record(std::int64_t(i)*10000000);
    frames.record(550000000); // one 50 ms stall
    for (int i=1;i<=45;++i) frames.record(550000000+std::int64_t(i)*10000000);
    assert(std::abs(frames.fps-92)<0.01f && frames.worstMs==50);
    frames.reset(5000000000); // hidden time excluded after reset
    for (int i=1;i<=50;++i) frames.record(5000000000+std::int64_t(i)*10000000);
    assert(std::abs(frames.fps-100)<0.01f);
    frames.reset(0);
    for (int i=1;i<=50;++i) frames.record(std::int64_t(i)*10000000,false);
    assert(frames.fps==0 && frames.averageMs==0); // occluded/failed presents do not inflate FPS
    QApplication app(argc,argv);
    QWidget host;
    host.resize(140,140);
    host.setStyleSheet("background: #101820;");
    QWidget surface(&host);
    surface.setGeometry(20,20,100,100);
    surface.setObjectName("glass");
    surface.setStyleSheet("QWidget#glass { background: transparent; }");
    auto* effect=new UI::GlassSurfaceEffect(&surface,12);
    surface.setGraphicsEffect(effect);
    QImage backdrop(100,100,QImage::Format_ARGB32);
    backdrop.fill(QColor(70,100,130));
    effect->setBackdrop(backdrop);
    QPushButton button("Tool",&surface);
    button.setGeometry(15,15,70,25);
    button.setStyleSheet("background: #0096c7; color: white;");
    host.show();
    app.processEvents();
    auto image=host.grab().toImage();
    assert(effect->hasBackdrop());
    assert(image.pixelColor(70,90)==QColor(70,100,130)); // no opaque Qt backing over the GPU image
    assert(image.pixelColor(20,20)==QColor(16,24,32)); // rounded transparent corner
    assert(image.pixelColor(55,45)!=QColor(70,100,130)); // controls remain visible
    effect->cornerRadius=0;
    effect->setBackdrop(backdrop);
    app.processEvents();
    const auto square=host.grab().toImage();
    assert(square.pixelColor(119,119)==QColor(70,100,130)); // header has no rounded lower corners
    // Native D3D parents cannot supply their scene through Qt's transparent
    // backing store. The captured GPU frame includes the unaffected corner pixels.
    surface.setProperty("canvasGlassSurface",true);
    effect->cornerRadius=12;
    backdrop.fill(QColor(70,100,130));
    const QColor canvasCorner(30,66,110);
    for(const QPoint corner:{QPoint(0,0),QPoint(99,0),QPoint(0,99),QPoint(99,99)})
        backdrop.setPixelColor(corner,canvasCorner);
    effect->setBackdrop(backdrop);
    app.processEvents();
    const auto nativeCorners=host.grab().toImage();
    for(const QPoint corner:{QPoint(20,20),QPoint(119,20),QPoint(20,119),QPoint(119,119)})
        assert(nativeCorners.pixelColor(corner)==canvasCorner);
    surface.move(25,25);app.processEvents();
    const auto moved=host.grab().toImage();
    assert(moved.pixelColor(25,25)==canvasCorner);
    assert(moved.pixelColor(20,20)==QColor(16,24,32)); // previous position cleared
    surface.move(20,20);
    surface.setProperty("canvasGlassSurface",false);
    backdrop.fill(QColor(70,100,130));effect->setBackdrop(backdrop);
    UI::GlassMenu popup;
    popup.setAttribute(Qt::WA_TranslucentBackground);
    popup.setStyleSheet("QMenu { background: transparent; color: white; padding: 10px; }");
    popup.addAction("Create node");
    popup.setFixedSize(100,100);
    auto* popupGlass=new UI::GlassSurfaceEffect(&popup,6);

    popupGlass->setBackdrop(backdrop);
    popup.show();
    app.processEvents();
    const auto menuImage=popup.grab().toImage();
    assert(menuImage.pixelColor(50,85)==QColor(70,100,130));
    popupGlass->setGlassEnabled(false);
    app.processEvents();
    const auto flatMenu = popup.grab().toImage();
    assert(flatMenu.pixelColor(50,85).alpha()==255);
    assert(flatMenu.pixelColor(50,85)!=QColor(70,100,130));
    popup.hide();
    effect->setGlassEnabled(false);
    assert(!effect->isEnabled() && !effect->hasBackdrop());
    app.processEvents();
    const auto flat = host.grab().toImage();
    assert(flat.pixelColor(70,90).alpha()==255 && flat.pixelColor(70,90)!=QColor(70,100,130));
    effect->setGlassEnabled(true);
    assert(effect->isEnabled() && surface.styleSheet()=="QWidget#glass { background: transparent; }");
    UI::GlassPanel direct(&host,12);
    direct.setGeometry(20,20,100,100);
    direct.setObjectName("directGlass");
    direct.setStyleSheet("QFrame#directGlass { background: transparent; border: none; }");
    auto* directEffect=new UI::GlassSurfaceEffect(&direct,12);
    directEffect->setGlassEnabled(true); directEffect->setBackdrop(backdrop); direct.show();
    app.processEvents();
    assert(direct.graphicsEffect()==nullptr);
    assert(host.grab().toImage().pixelColor(70,90)==QColor(70,100,130));
    directEffect->setGlassEnabled(false); app.processEvents();
    assert(host.grab().toImage().pixelColor(70,90)!=QColor(70,100,130));
    directEffect->setGlassEnabled(true); directEffect->setBackdrop(backdrop); app.processEvents();
    assert(host.grab().toImage().pixelColor(70,90)==QColor(70,100,130));
    std::cout<<"PASS: Qt glass composition, rounded transparency, opaque controls\n";
}
