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
    void setMotionHold(bool on) {m_motionHold=on;}
    void setTongueAtBottom(bool on) {m_tongueBottom=on;}
    void setPinned(bool pinned) {m_pinned=pinned;}
    bool pinned() const {return m_pinned;}

    // ---- GPU motion ----
    // While a slide or collapse runs, the live widget is parked off the canvas and the canvas draws
    // the panel's glass and a snapshot of its controls at motionRect() instead, the way the node
    // docking panels are drawn. Nothing in Qt is moved, repainted or re-laid out per frame, so the
    // panel and its buttons cannot flash.
    bool inMotion() const {return m_motion;}
    QRect motionRect() const {return m_motionRect;} // parent coordinates
    quint64 motionSerial() const {return m_motionSerial;}
    // Where the panel is (or lands when the motion ends), in parent coordinates.
    QPoint placedPos() const {return m_motion?m_motionTarget:pos();}
    QRect placedGeometry() const {return m_motion?m_motionRect:geometry();}
    void place(QPoint position) {if(m_motion)m_motionTarget=position;else move(position);}
    // Snapshots the controls as they are now (or the frame in flight) and parks the widget.
    void beginMotion() {
        const QRect from=m_motion?m_motionRect:geometry();
        QImage image=m_motion?motionImage():snapshot();
        m_from=image;m_to={};m_fromRect=from;m_mix=0.0;
        if(!m_motion) {
            m_motion=true;m_motionTarget=pos();m_motionRect=from;
            move(-30000,-30000);
            // Settle Qt's paint of the vacated area before the canvas presents the moving copy.
            if(auto* parent=parentWidget())parent->repaint(from);
        }
        m_motionRect=from;++m_motionSerial;renderMotionFrame();
    }
    // A collapse/expand cross-fades into the controls' final layout (already applied, widget parked).
    void captureMotionTarget() {m_to=snapshot();m_toRect=QRect(m_motionTarget,size());}
    QRect motionTargetRect() const {return m_toRect;}
    void setMotionFrame(const QRect& rect,double mix=0.0,bool present=true) {
        if(!m_motion)return;
        if(rect==m_motionRect&&mix==m_mix)return;
        if(mix!=m_mix||rect.size()!=m_motionRect.size())++m_motionSerial;
        m_motionRect=rect;m_mix=mix;
        if(present)renderMotionFrame();
    }
    // Presents a canvas frame now (panels that move together present once per step).
    void presentMotion() {renderMotionFrame();}
    void endMotion() {
        if(!m_motion)return;
        m_motion=false;m_from={};m_to={};
        move(m_motionTarget);
        ++m_motionSerial;
        // The live panel paints over a fresh canvas frame right away (its paint refreshes the backdrop).
        if(isVisible())repaint();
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
            m_ahAnim=new QVariantAnimation(this);m_ahAnim->setDuration(220);m_ahAnim->setEasingCurve(QEasingCurve::InOutCubic);
            QObject::connect(m_ahAnim,&QVariantAnimation::valueChanged,m_ahAnim,[this](const QVariant& value){
                m_ahProgress=value.toDouble();placeAutoHide();updateTongue();
            });
            QObject::connect(m_ahAnim,&QVariantAnimation::finished,m_ahAnim,[this]{endMotion();updateTongue();});
        }
        if(!m_tongue&&parentWidget())m_tongue=new EdgeTongue(parentWidget());
        m_ahOn=true;if(!m_ahTimer->isActive())m_ahTimer->start();
    }
    void stopAutoHide() {
        m_ahOn=false;
        if(m_ahTimer)m_ahTimer->stop();
        // Only a running slide owns the motion; a collapse cross-fade keeps its own.
        if(m_ahAnim&&m_ahAnim->state()==QAbstractAnimation::Running) {m_ahAnim->stop();endMotion();}
        if(m_ahProgress!=0.0) {m_ahProgress=0.0;if(m_homeSet)move(m_home);}
        updateTongue();
    }
    // Extra reasons to keep the panel open (a drag in progress, ...).
    void setAutoHideHold(std::function<bool()> hold) {m_ahHold=std::move(hold);}
    QPoint autoHideShift() const {
        if(!m_ahOn||m_ahProgress<=0.0)return {};
        if(m_ahEdge==Qt::LeftEdge)return {-int((width()-edgeExt(Qt::LeftEdge)-m_ahPeek)*m_ahProgress),0};
        if(m_ahEdge==Qt::BottomEdge)return {0,int((height()-edgeExt(Qt::BottomEdge)-m_ahPeek)*m_ahProgress)};
        return {};
    }
protected:
    void renderMotionFrame() {if(m_refresh&&!m_refreshing) {m_refreshing=true;m_refresh();m_refreshing=false;}}
    void placeAutoHide() {
        if(!m_homeSet)return;
        const QPoint at=m_home+autoHideShift();
        const bool sliding=m_ahAnim&&m_ahAnim->state()==QAbstractAnimation::Running;
        if(sliding&&!m_motion)beginMotion();
        if(!m_motion) {move(at);return;}
        m_motionTarget=at;
        if(sliding)setMotionFrame(QRect(at,size()));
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
    void setAutoHideTarget(double target) {
        if(m_ahAnim->state()==QAbstractAnimation::Running) {
            if(m_ahAnim->endValue().toDouble()==target)return;
        } else if(m_ahProgress==target)return;
        m_ahAnim->stop();m_ahAnim->setStartValue(m_ahProgress);m_ahAnim->setEndValue(target);m_ahAnim->start();
    }
private:
    Qt::Edges m_edges;QMargins m_base;bool m_baseSet{false};
    bool m_pinned{false},m_ahOn{false},m_homeSet{false},m_motionHold{false},m_tongueBottom{false};
    QPoint m_home;Qt::Edge m_ahEdge{Qt::LeftEdge};int m_ahPeek{14};double m_ahProgress{0.0};
    EdgeTongue* m_tongue{nullptr};
    QTimer* m_ahTimer{nullptr};QVariantAnimation* m_ahAnim{nullptr};QElapsedTimer m_ahLeave;std::function<bool()> m_ahHold;
    bool m_motion{false},m_snapshotting{false};
    QRect m_motionRect,m_fromRect,m_toRect;QPoint m_motionTarget;
    QImage m_from,m_to;double m_mix{0.0};quint64 m_motionSerial{0};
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
        // While a slide runs, a slightly stale capture is better than flashing the fallback fill.
        const bool moving=m_motionHold||(m_ahAnim&&m_ahAnim->state()==QAbstractAnimation::Running);
        if((m_glass || property("canvasGlassSurface").toBool()) && m_backdrop.size()==size() && (m_capturePosition==glassAnchor(this)||moving)) {
            painter.drawImage(QPoint(),m_backdrop); // exact GPU pixels, no second clip/border/filter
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
