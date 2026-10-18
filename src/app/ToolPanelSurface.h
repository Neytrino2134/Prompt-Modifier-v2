#include "app/ThemePalette.h"
#include "GlassAppearance.h"
#pragma once
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <functional>

namespace UI {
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
        m_backdrop=image;m_capturePosition=mapToGlobal(QPoint());update();
    }
    void setGlassEnabled(bool enabled) {m_glass=enabled;m_backdrop={};update();}
    void setBackdropRefresh(std::function<void()> refresh) {m_refresh=std::move(refresh);}
protected:
    void paintEvent(QPaintEvent*) override {
        // Moving/resizing must never stretch or reuse the old canvas crop. Refresh
        // on the first paint at the new geometry; all following paints reuse it.
        if((m_glass || property("canvasGlassSurface").toBool()) && (m_backdrop.size()!=size() || m_capturePosition!=mapToGlobal(QPoint())) && m_refresh && !m_refreshing) {
            m_refreshing=true;m_refresh();m_refreshing=false;
        }
        QPainter painter(this);
        if((m_glass || property("canvasGlassSurface").toBool()) && m_backdrop.size()==size() && m_capturePosition==mapToGlobal(QPoint())) {
            painter.drawImage(QPoint(),m_backdrop); // exact GPU pixels, no second clip/border/filter
            return;
        }
        painter.setRenderHint(QPainter::Antialiasing);
        const auto customRect=property("glassSurfaceRect").toRectF();
        const auto bounds=customRect.isValid()?customRect:QRectF(rect()).adjusted(.5,.5,-.5,-.5);
        QPainterPath shape;shape.addRoundedRect(bounds,m_radius,m_radius);
        QLinearGradient fill(0,0,0,height());fill.setColorAt(0,UI::Theme::color(28,40,58));fill.setColorAt(1,UI::Theme::color(15,23,37));
        painter.setBrush(fill);painter.setPen(GlassAppearance::borderEnabled&&!property("glassBorderless").toBool()?QPen(GlassAppearance::borderColor,1):QPen(Qt::NoPen));painter.drawPath(shape);
    }
private:
    float m_radius;
    bool m_glass{false},m_refreshing{false};
    QImage m_backdrop;
    QPoint m_capturePosition;
    std::function<void()> m_refresh;
};
}
