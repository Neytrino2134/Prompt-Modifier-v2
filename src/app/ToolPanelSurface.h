#include "app/ThemePalette.h"
#include "GlassAppearance.h"
#pragma once
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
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
