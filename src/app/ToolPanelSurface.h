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
    void setPinned(bool pinned) {m_pinned=pinned;}
    bool pinned() const {return m_pinned;}
    // The panel keeps its "home" place; auto-hide only shifts it towards the docked edge.
    void placeHome(QPoint home) {m_home=home;m_homeSet=true;move(home+autoHideShift());}
    QPoint home() const {return m_home;}
    void startAutoHide(Qt::Edge edge,int peek) {
        m_ahEdge=edge;m_ahPeek=peek;
        if(!m_ahTimer) {
            m_ahTimer=new QTimer(this);m_ahTimer->setInterval(60);
            QObject::connect(m_ahTimer,&QTimer::timeout,m_ahTimer,[this]{tickAutoHide();});
            m_ahAnim=new QVariantAnimation(this);m_ahAnim->setDuration(220);m_ahAnim->setEasingCurve(QEasingCurve::InOutCubic);
            QObject::connect(m_ahAnim,&QVariantAnimation::valueChanged,m_ahAnim,[this](const QVariant& value){
                m_ahProgress=value.toDouble();if(m_homeSet)move(m_home+autoHideShift());
            });
        }
        m_ahOn=true;if(!m_ahTimer->isActive())m_ahTimer->start();
    }
    void stopAutoHide() {
        m_ahOn=false;
        if(m_ahTimer)m_ahTimer->stop();
        if(m_ahAnim)m_ahAnim->stop();
        if(m_ahProgress!=0.0) {m_ahProgress=0.0;if(m_homeSet)move(m_home);}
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
    void tickAutoHide() {
        if(!m_ahOn||!parentWidget()||!isVisible())return;
        const QRect visible=geometry()&parentWidget()->rect();
        const bool hovered=visible.adjusted(-2,-2,2,2).contains(parentWidget()->mapFromGlobal(QCursor::pos()));
        const bool hold=m_pinned||!ToolbarStyle::autoHide||QApplication::activePopupWidget()||(m_ahHold&&m_ahHold());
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
    bool m_pinned{false},m_ahOn{false},m_homeSet{false};
    QPoint m_home;Qt::Edge m_ahEdge{Qt::LeftEdge};int m_ahPeek{14};double m_ahProgress{0.0};
    QTimer* m_ahTimer{nullptr};QVariantAnimation* m_ahAnim{nullptr};QElapsedTimer m_ahLeave;std::function<bool()> m_ahHold;
protected:
    void paintEvent(QPaintEvent*) override {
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
