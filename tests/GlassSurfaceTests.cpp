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
    // Animated backgrounds may reuse the control layer, but real control updates
    // must invalidate it. Exercise a style/text change with a stationary backdrop.
    const auto oldControl=image.copy(35,35,70,25);
    button.setText("Updated");
    button.setStyleSheet("background: #e85d04; color: white;");
    app.processEvents();
    assert(host.grab().toImage().copy(35,35,70,25)!=oldControl);
    button.setText("Tool");
    button.setStyleSheet("background: #0096c7; color: white;");
    app.processEvents();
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
    // Production tool panels preserve every GPU edge pixel and never apply a
    // second rounded clip or a subtree effect. Refresh before painting a moved crop.
    direct.hide();surface.hide();
    UI::ToolPanelSurface tools(&host,12);tools.setGeometry(20,20,100,100);
    tools.setObjectName("tools");tools.setStyleSheet("QWidget#tools {background:transparent;border:none;}");
    auto* toolGlass=new UI::GlassSurfaceEffect(&tools,12);
    toolGlass->setGlassEnabled(true);
    QImage gpu(100,100,QImage::Format_ARGB32);gpu.fill(QColor(70,100,130));
    for(int y=0;y<100;++y)for(int x=0;x<100;++x)
        if(x<12 || y<12 || x>=88 || y>=88)gpu.setPixelColor(x,y,QColor(x+30,y+40,110));
    toolGlass->setBackdrop(gpu);tools.show();app.processEvents();
    auto toolImage=host.grab().toImage();
    assert(tools.graphicsEffect()==nullptr);
    for(int y=0;y<100;++y)for(int x=0;x<100;++x)
        assert(toolImage.pixelColor(x+20,y+20)==gpu.pixelColor(x,y));
    int refreshed=0;
    tools.setBackdropRefresh([&] {
        ++refreshed;QImage fresh(tools.size(),QImage::Format_ARGB32);
        fresh.fill(QColor(31,79,142));toolGlass->setBackdrop(fresh);
    });
    tools.move(25,25);app.processEvents();toolImage=host.grab().toImage();
    assert(refreshed==1 && toolImage.pixelColor(25,25)==QColor(31,79,142));
    assert(toolImage.pixelColor(20,20)==QColor(16,24,32));
    tools.resize(95,90);app.processEvents();host.grab();assert(refreshed==2);
    QPushButton liveControl("Tool",&tools);liveControl.setGeometry(15,15,60,25);
    liveControl.setStyleSheet("background:#0096c7;color:white;");liveControl.show();app.processEvents();
    assert(host.grab().toImage().pixelColor(50,50)!=QColor(31,79,142));
    assert(refreshed==2); // child updates do not trigger a new GPU crop
    toolGlass->setGlassEnabled(false);app.processEvents();
    toolImage=host.grab().toImage();assert(toolImage.pixelColor(70,95)!=QColor(31,79,142));
    assert(refreshed==2 && !toolGlass->hasBackdrop());
    toolGlass->setGlassEnabled(true);app.processEvents();host.grab();assert(refreshed==3);
    // Native opaque mode uses the same captured GPU corners as glass mode.
    tools.setProperty("canvasGlassSurface",true);toolGlass->setGlassEnabled(false);
    QImage opaque(tools.size(),QImage::Format_ARGB32);opaque.fill(QColor(28,40,58));
    opaque.setPixelColor(0,0,QColor(32,65,98));toolGlass->setBackdrop(opaque);
    app.processEvents();toolImage=host.grab().toImage();
    assert(toolImage.pixelColor(tools.x(),tools.y())==QColor(32,65,98));
    tools.move(27,27);app.processEvents();host.grab();assert(refreshed==4);
    // All popup classes share transparent corners and live GPU backgrounds.
    UI::UnifiedMenuStyle::instance();
    QMenu plain;
    UI::GlassMenu canvasMenu;
    for (QMenu* popup : {&plain,static_cast<QMenu*>(&canvasMenu)}) {
        popup->addAction("Command");
        popup->ensurePolished();
        popup->show();app.processEvents();
        popup->resize(180,80);app.processEvents();
        assert(popup->property("unifiedMenuStyle").toBool());
        assert(popup->testAttribute(Qt::WA_TranslucentBackground));
        QImage menuImage(popup->size(),QImage::Format_ARGB32_Premultiplied);
        menuImage.fill(Qt::transparent);
        menuImage=popup->grab().toImage();
        assert(menuImage.pixelColor(0,0).alpha()==0);
        assert(menuImage.pixelColor(90,70).alpha()>0);
        QImage menuGpu(popup->size(),QImage::Format_ARGB32);
        menuGpu.fill(QColor(30,80,130));
        UI::GlassSurfaceEffect menuEffect(popup,UI::UnifiedMenuStyle::radius);
        menuEffect.setGlassEnabled(true);
        menuEffect.setBackdrop(menuGpu);
        menuImage=popup->grab().toImage();
        assert(menuImage.pixelColor(90,70)==QColor(30,80,130));
        assert(menuImage.pixelColor(0,0).alpha()==0);
        menuEffect.setGlassEnabled(false);
        menuImage=popup->grab().toImage();
        assert(menuImage.pixelColor(90,70).alpha()==255);
        assert(menuImage.pixelColor(0,0).alpha()==0);
        popup->hide();
    }
    std::cout<<"PASS: Qt glass composition, rounded transparency, opaque controls\n";
}
