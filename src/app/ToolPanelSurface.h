#include "app/ThemePalette.h"
#include "GlassAppearance.h"
#pragma once
#include "ToolbarStyle.h"
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QApplication>
#include <QCursor>
#include <QElapsedTimer>
#include <QLayout>
#include <QTimer>
#include <QVariantAnimation>
#include <algorithm>
#include <cmath>
#include <functional>

namespace UI {
// Position that decides whether a glass crop is still current. Moving the main
// window does not change what lies under its panels, so they compare against
// the window; popups move over the canvas, so they compare screen positions.
inline QPoint glassAnchor(const QWidget* widget) {
    const auto* top=widget->window();
    const auto type=top->windowType();
    if(type==Qt::Popup||type==Qt::ToolTip||type==Qt::Tool)return widget->mapToGlobal(QPoint());
    return widget->mapTo(top,QPoint());
}
// The small handle left at the window edge while an auto-hidden panel is away; hovering it brings the panel back.
class EdgeTongue : public QWidget {
public:
    explicit EdgeTongue(QWidget* parent) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        hide();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(QRectF(-8,0,width()+8,height()),6,6); // the edge side is cut off by the window
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(QColor(20,36,56)));
        p.drawPath(path);
        // Light grey grip bar; no outline and no hover highlight.
        p.setBrush(UI::Theme::color(QColor(100,116,139,150)));
        p.drawRoundedRect(QRectF(width()/2.0-1.5,height()/2.0-9,3,18),1.5,1.5);
    }
};

// A panel owns only its background. Qt paints live child controls separately;
// the GPU owns the glass outline, including the canvas pixels outside its corners.
class ToolPanelSurface : public QWidget {
public:
    explicit ToolPanelSurface(QWidget* parent=nullptr,float radius=10) : QWidget(parent),m_radius(radius) {
        setProperty("testPanelGlass",true);
        setAutoFillBackground(false);
        setAttribute(Qt::WA_StyledBackground,false);
    }
    void setBackdrop(const QImage& image) {
        m_backdrop=image;m_passthrough=false;m_capturePosition=glassAnchor(this);update();
    }
    void setPassthrough(const QRect& localRect) {
        const QPoint position=glassAnchor(this);
        if(m_passthrough&&m_passRect==localRect&&m_capturePosition==position)return;
        m_passthrough=true;m_passRect=localRect;m_backdrop={};m_capturePosition=position;update();
    }
    void setGlassEnabled(bool enabled) {m_glass=enabled;m_backdrop={};m_passthrough=false;update();}
    void setBackdropRefresh(std::function<void()> refresh) {m_refresh=std::move(refresh);}

    // True while an open popup (menu, combo list) was opened from `panel`'s own controls. Canvas or
    // header context menus must not bring a hidden panel back.
    static bool popupOwned(const QWidget* panel) {
        const QWidget* popup=QApplication::activePopupWidget();
        if(!popup)return false;
        for(const QWidget* w=popup;w;w=w->parentWidget())if(w==panel)return true;
        return false;
    }
    // ---- Modern edge-docked style ----
    // A docked edge has no rounding: the panel grows past the canvas edge by its corner radius
    // (the canvas clips it), so only the free corners stay rounded.
    int edgeExt(Qt::Edge edge) const {return (m_edges&edge)?int(m_radius)+1:0;}
    Qt::Edges attachedEdges() const {return m_edges;}
    void setAttachedEdges(Qt::Edges edges) {
        if(m_edges==edges)return;
        m_edges=edges;applyEdgeMargins();update();
    }
    // Call after the panel rebuilt its layout margins.
    void resetEdgeBase() {m_baseSet=false;applyEdgeMargins();}
    void setTongueAtBottom(bool on) {m_tongueBottom=on;}
    void setPinned(bool pinned) {m_pinned=pinned;}
    bool pinned() const {return m_pinned;}

    // ---- GPU motion ----
    // Hide/show/collapse work like the node docking panels: the live widget is parked off the
    // canvas, and the canvas draws the panel's glass and a snapshot of its controls at
    // motionRect() with motionOpacity(). Progress comes from a clock read in the canvas frame
    // (stepMotion), so every presented frame shows the right state and nothing in Qt is moved,
    // repainted or re-laid out while it runs.
    static constexpr int kMotionMs=170;
    static constexpr int kMotionShift=18; // a hiding panel drifts this far towards its edge while it fades
    bool inMotion() const {return m_motion;}
    bool paintsMotion() const {
        return m_motion && (isVisible() || (m_hideLiveDuringMotion && parentWidget() && parentWidget()->isVisible()));
    }
    bool isSnapshotting() const {return m_snapshotting;}
    QRect motionRect() const {return m_motionRect;} // parent coordinates
    double motionOpacity() const {return m_motionOpacity;}
    quint64 motionSerial() const {return m_motionSerial;}
    // Where the panel is (or lands when the motion ends), in parent coordinates.
    QPoint placedPos() const {return m_motion?m_motionTarget:pos();}
    QRect placedGeometry() const {return m_motion?m_motionRect:geometry();}
    void place(QPoint position) {if(m_motion)m_motionTarget=position;else move(position);}
    // Snapshots the controls (or the frame in flight) and parks the widget. The motion starts
    // where the panel is now shown, unless setMotionStart() says otherwise.
    void beginMotion(bool hideLiveWidget=false) {
        if(!m_motion) {
            m_from=snapshot();m_fromRect=geometry();
            m_motion=true;m_motionTarget=pos();m_motionRect=geometry();m_motionOpacity=1.0;
            m_hideLiveDuringMotion=hideLiveWidget;
            if(hideLiveWidget)hide();else move(-30000,-30000);
        } else {
            m_from=motionImage();m_fromRect=m_motionRect;
        }
        m_to={};m_mix=0.0;
        m_startRect=m_motionRect;m_startOpacity=m_motionOpacity;
        m_endRect=m_motionRect;m_endOpacity=m_motionOpacity;
        ++m_motionGeneration;++m_motionSerial;
    }
    void setMotionStart(const QRect& rect,double opacity) {m_motionRect=m_startRect=rect;m_motionOpacity=m_startOpacity=opacity;}
    // A collapse/expand cross-fades into the controls' final layout (already applied, widget parked).
    void captureMotionTarget() {m_to=snapshot();m_toRect=QRect(m_motionTarget,size());}
    QRect motionTargetRect() const {return m_toRect;}
    // Runs from the start state to `rect`/`opacity` (ease-out); `done` runs once it has been shown.
    void runMotion(const QRect& rect,double opacity,std::function<void()> done={},QElapsedTimer clock={}) {
        if(!m_motion)return;
        m_endRect=rect;m_endOpacity=opacity;m_done=std::move(done);
        if(!clock.isValid())clock.start();
        m_motionClock=clock;
        if(auto* parent=parentWidget())parent->update(); // the canvas frame request
    }
    // Called by the canvas for each frame; true while the motion still needs frames.
    bool stepMotion(const QElapsedTimer& frameClock) {
        if(!m_motion||!m_motionClock.isValid())return false;
        const double t=std::clamp(double(m_motionClock.msecsTo(frameClock))/kMotionMs,0.0,1.0);
        const double e=1.0-(1.0-t)*(1.0-t)*(1.0-t);
        const auto mix=[e](int a,int b){return a+int(std::lround((b-a)*e));};
        const QRect rect(QPoint(mix(m_startRect.left(),m_endRect.left()),mix(m_startRect.top(),m_endRect.top())),
                         QSize(mix(m_startRect.width(),m_endRect.width()),mix(m_startRect.height(),m_endRect.height())));
        const double crossfade=m_to.isNull()?0.0:e;
        if(crossfade!=m_mix||rect.size()!=m_motionRect.size())++m_motionSerial;
        m_motionRect=rect;m_mix=crossfade;
        m_motionOpacity=m_startOpacity+(m_endOpacity-m_startOpacity)*e;
        if(t<1.0)return true;
        m_motionClock.invalidate();
        // Widgets change after this frame is presented, never inside it.
        QTimer::singleShot(0,this,[this,generation=m_motionGeneration]{
            if(generation!=m_motionGeneration||!m_motion)return;
            auto done=std::move(m_done);
            if(done)done();else endMotion();
        });
        return false;
    }
    void endMotion() {
        if(!m_motion)return;
        m_motion=false;m_from={};m_to={};m_done={};m_motionClock.invalidate();
        m_hideLiveDuringMotion=false;
        ++m_motionGeneration;++m_motionSerial;
        move(m_motionTarget);
    }
    // The controls of the frame in flight, at motionRect() size.
    QImage motionImage() const {
        if(m_to.isNull()||m_from.isNull())return m_from;
        const qreal dpr=m_from.devicePixelRatio();
        QImage image((QSizeF(m_motionRect.size())*dpr).toSize().expandedTo({1,1}),QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr);image.fill(Qt::transparent);
        QPainter painter(&image);
        // Both layouts keep the corner the panel is anchored to (where its collapse button sits).
        const bool right=m_fromRect.right()==m_toRect.right()&&m_fromRect.left()!=m_toRect.left();
        const bool bottom=m_fromRect.bottom()==m_toRect.bottom()&&m_fromRect.top()!=m_toRect.top();
        const auto anchored=[&](const QRect& source) {
            return QPoint(right?m_motionRect.width()-source.width():0,bottom?m_motionRect.height()-source.height():0);
        };
        painter.setOpacity(1.0-m_mix);painter.drawImage(anchored(m_fromRect),m_from);
        // Additive mix keeps pixels shared by both layouts fully opaque through the cross-fade.
        painter.setCompositionMode(QPainter::CompositionMode_Plus);
        painter.setOpacity(m_mix);painter.drawImage(anchored(m_toRect),m_to);
        return image;
    }
    // The canvas paints the panel's own background: the snapshot keeps only the controls.
    QImage snapshot() {
        const qreal dpr=devicePixelRatioF();
        QImage image((QSizeF(size())*dpr).toSize().expandedTo({1,1}),QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr);image.fill(Qt::transparent);
        m_snapshotting=true;
        render(&image,QPoint(),QRegion(),QWidget::DrawChildren);
        m_snapshotting=false;
        return image;
    }

    // The panel keeps its "home" place; auto-hide only shifts it towards the docked edge.
    void placeHome(QPoint home) {m_home=home;m_homeSet=true;placeAutoHide();updateTongue();}
    QPoint home() const {return m_home;}
    void startAutoHide(Qt::Edge edge,int peek) {
        m_ahEdge=edge;m_ahPeek=peek;
        if(!m_ahTimer) {
            m_ahTimer=new QTimer(this);m_ahTimer->setInterval(60);
            QObject::connect(m_ahTimer,&QTimer::timeout,m_ahTimer,[this]{tickAutoHide();});
        }
        if(!m_tongue&&parentWidget())m_tongue=new EdgeTongue(parentWidget());
        m_ahOn=true;if(!m_ahTimer->isActive())m_ahTimer->start();
    }
    void stopAutoHide() {
        m_ahOn=false;
        if(m_ahTimer)m_ahTimer->stop();
        // Only an auto-hide motion is ended here; a collapse cross-fade keeps its own.
        if(m_ahMotion) {m_ahMotion=false;endMotion();}
        m_ahGoal=0.0;
        if(m_ahProgress!=0.0) {m_ahProgress=0.0;if(m_homeSet)move(m_home);}
        updateTongue();
    }
    // Extra reasons to keep the panel open (a drag in progress, ...).
    void setAutoHideHold(std::function<bool()> hold) {m_ahHold=std::move(hold);}
    QPoint autoHideShift() const {return m_ahOn&&m_ahProgress>0.0?hiddenShift():QPoint();}
protected:
    // How far the hidden panel sits from its home: fully past the docked edge.
    QPoint hiddenShift() const {
        if(m_ahEdge==Qt::LeftEdge)return {-(width()-edgeExt(Qt::LeftEdge)-m_ahPeek),0};
        if(m_ahEdge==Qt::BottomEdge)return {0,height()-edgeExt(Qt::BottomEdge)-m_ahPeek};
        return {};
    }
    QPoint edgeDrift() const {return m_ahEdge==Qt::BottomEdge?QPoint(0,kMotionShift):QPoint(-kMotionShift,0);}
    void placeAutoHide() {
        if(!m_homeSet)return;
        if(!m_motion) {move(m_home+autoHideShift());return;}
        if(m_ahMotion)m_motionTarget=m_home+(m_ahGoal>=1.0?hiddenShift():QPoint());
    }
    void applyEdgeMargins() {
        auto* l=layout();if(!l)return;
        if(!m_baseSet) {
            // The base is what the layout had before this panel added its own extension.
            m_base=l->contentsMargins();
            m_baseSet=true;
        }
        const QMargins applied(edgeExt(Qt::LeftEdge),edgeExt(Qt::TopEdge),edgeExt(Qt::RightEdge),edgeExt(Qt::BottomEdge));
        l->setContentsMargins(m_base+applied);
        l->invalidate();l->activate();adjustSize();
    }
    // The handle is shown only while the panel is fully away.
    void updateTongue() {
        if(!m_tongue)return;
        if(!(m_ahOn&&isVisible()&&m_ahProgress>=0.98&&parentWidget())) {m_tongue->hide();return;}
        const int h=40,w=12;
        if(m_ahEdge==Qt::LeftEdge) {
            // Bottom-anchored handles stay in the window corner (the middle of a one-row bar), however tall the panel is.
            const int centre=m_tongueBottom?parentWidget()->height()-18:m_home.y()+height()/2;
            const int y=std::clamp(centre-h/2,0,std::max(0,parentWidget()->height()-h));
            m_tongue->setGeometry(0,y,w,h);
        }
        m_tongue->show();m_tongue->raise();
    }
    void tickAutoHide() {
        if(!m_ahOn||!parentWidget())return;
        if(!isVisible()) {updateTongue();return;}
        const QPoint cursor=parentWidget()->mapFromGlobal(QCursor::pos());
        const QRect visible=placedGeometry()&parentWidget()->rect();
        const bool tongueHot=m_tongue&&m_tongue->isVisible()&&m_tongue->geometry().adjusted(0,-6,6,6).contains(cursor);
        if(m_tongue&&m_tongue->property("hot").toBool()!=tongueHot) {m_tongue->setProperty("hot",tongueHot);m_tongue->update();}
        const bool hovered=tongueHot||visible.adjusted(-2,-2,2,2).contains(cursor);
        const bool hold=m_pinned||!ToolbarStyle::autoHide||popupOwned(this)||(m_ahHold&&m_ahHold());
        if(hovered||hold) {m_ahLeave.invalidate();setAutoHideTarget(0.0);return;}
        if(!m_ahLeave.isValid())m_ahLeave.start();
        if(m_ahLeave.elapsed()>450)setAutoHideTarget(1.0);
    }
    // Hiding fades the panel out while it drifts a little towards its edge; showing reverses it.
    void setAutoHideTarget(double target) {
        if(m_ahGoal==target)return;
        if(m_motion&&!m_ahMotion)return; // a collapse is running; decide again on the next tick
        m_ahGoal=target;
        const bool fromHidden=!m_motion&&m_ahProgress>=1.0;
        beginMotion();m_ahMotion=true;
        const QRect home(m_home,size()),away(m_home+edgeDrift(),size());
        if(fromHidden)setMotionStart(away,0.0);
        if(target<1.0) {m_ahProgress=0.0;updateTongue();} // the handle leaves as the panel starts to return
        placeAutoHide();
        runMotion(target>=1.0?away:home,target>=1.0?0.0:1.0,[this,target]{
            m_ahMotion=false;m_ahProgress=target;endMotion();updateTongue();
        });
    }
private:
    Qt::Edges m_edges;QMargins m_base;bool m_baseSet{false};
    bool m_pinned{false},m_ahOn{false},m_homeSet{false},m_tongueBottom{false};
    QPoint m_home;Qt::Edge m_ahEdge{Qt::LeftEdge};int m_ahPeek{14};double m_ahProgress{0.0};
    EdgeTongue* m_tongue{nullptr};
    QTimer* m_ahTimer{nullptr};QElapsedTimer m_ahLeave;std::function<bool()> m_ahHold;
    double m_ahGoal{0.0};bool m_ahMotion{false};
    bool m_motion{false},m_snapshotting{false};
    QRect m_motionRect,m_fromRect,m_toRect,m_startRect,m_endRect;QPoint m_motionTarget;
    double m_motionOpacity{1.0},m_startOpacity{1.0},m_endOpacity{1.0};
    bool m_hideLiveDuringMotion{false};
    QImage m_from,m_to;double m_mix{0.0};quint64 m_motionSerial{0},m_motionGeneration{0};
    QElapsedTimer m_motionClock;std::function<void()> m_done;
protected:
    void paintEvent(QPaintEvent*) override {
        if(m_snapshotting)return; // the canvas draws the background of the moving copy

        // Moving/resizing must never stretch or reuse the old canvas crop. Refresh
        // on the first paint at the new geometry; all following paints reuse it.
        const bool captured=m_passthrough || m_backdrop.size()==size();
        if((m_glass || property("canvasGlassSurface").toBool()) && (!captured || m_capturePosition!=glassAnchor(this)) && m_refresh && !m_refreshing) {
            m_refreshing=true;m_refresh();m_refreshing=false;
        }
        QPainter painter(this);
        if(m_passthrough && m_capturePosition==glassAnchor(this)) {
            // The live GPU glass is visible through the canvas part; off-canvas parts get the fallback fill.
            painter.setRenderHint(QPainter::Antialiasing);
            const auto passBounds=property("glassSurfaceRect").toRectF();
            QPainterPath shape;shape.addRoundedRect(passBounds.isValid()?passBounds:QRectF(rect()).adjusted(.5,.5,-.5,-.5),m_radius,m_radius);
            QLinearGradient gradient(0,0,0,height());gradient.setColorAt(0,UI::Theme::color(28,40,58));gradient.setColorAt(1,UI::Theme::color(15,23,37));
            const QBrush fill=GlassAppearance::flatPanels?QBrush(UI::Theme::color(GlassAppearance::flatPanelColor())):QBrush(gradient);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.fillRect(rect(),Qt::transparent);
            painter.fillPath(shape,fill);
            // Popups stay opaque: a clear region would show the header, panels and modal windows behind them.
            return;
        }
        if((m_glass || property("canvasGlassSurface").toBool()) && m_backdrop.size()==size() && m_capturePosition==glassAnchor(this)) {
            // Exact GPU pixels, no second clip/border/filter. The swap chain ignores alpha, so the
            // backdrop is drawn opaque: blended, it let whatever Qt drew there before (the node
            // palette under the landing pill) show through for a few frames.
            QImage opaque(m_backdrop.constBits(),m_backdrop.width(),m_backdrop.height(),m_backdrop.bytesPerLine(),QImage::Format_RGB32);
            opaque.setDevicePixelRatio(m_backdrop.devicePixelRatio());
            painter.drawImage(QPoint(),opaque);
            return;
        }
        painter.setRenderHint(QPainter::Antialiasing);
        const auto customRect=property("glassSurfaceRect").toRectF();
        const auto bounds=customRect.isValid()?customRect:QRectF(rect()).adjusted(.5,.5,-.5,-.5);
        QPainterPath shape;shape.addRoundedRect(bounds,m_radius,m_radius);
        QLinearGradient gradient(0,0,0,height());gradient.setColorAt(0,UI::Theme::color(28,40,58));gradient.setColorAt(1,UI::Theme::color(15,23,37));
        const QBrush fill=GlassAppearance::flatPanels?QBrush(UI::Theme::color(GlassAppearance::flatPanelColor())):QBrush(gradient);
        painter.setBrush(fill);painter.setPen(GlassAppearance::borderEnabled&&!property("glassBorderless").toBool()?QPen(GlassAppearance::borderColor,1):QPen(Qt::NoPen));painter.drawPath(shape);
    }
private:
    float m_radius;
    bool m_glass{false},m_refreshing{false},m_passthrough{false};
    QImage m_backdrop;
    QRect m_passRect;
    QPoint m_capturePosition;
    std::function<void()> m_refresh;
};
}
