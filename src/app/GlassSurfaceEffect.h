#include "app/ThemePalette.h"
#include "ToolPanelSurface.h"
#include "UnifiedMenuStyle.h"
#pragma once
#include <QGraphicsEffect>
#include <QMenu>
#include <QFrame>
#include <QPointer>
#include <QWidget>
#include <QPainter>
#include <QPainterPath>

namespace UI {
// Top-level QMenu does not reliably compose QWidget graphics effects on Windows.
// Paint its backdrop directly, then let QMenu draw actions normally.
class GlassMenu : public QMenu {
public:
    using QMenu::QMenu;
    void setBackdrop(const QImage& image) { backdrop = image; update(); }
    void setGlassEnabled(bool enabled) { glassEnabled = enabled; backdrop = {}; update(); }
protected:
    void paintEvent(QPaintEvent* event) override {
        if (!property("unifiedMenuStyle").toBool()) {
            setProperty("menuGlassEnabled",glassEnabled);
            UnifiedMenuStyle::paint(this,backdrop);
        }
        QMenu::paintEvent(event);
    }
private:
    bool glassEnabled{true};
    QImage backdrop;
};

// Paint only the backdrop; child controls keep their own Qt backing-store cache.
class GlassPanel : public QFrame {
public:
    explicit GlassPanel(QWidget* parent = nullptr, float radius = 12) : QFrame(parent), m_radius(radius) {}
    void setBackdrop(const QImage& image) { m_backdrop=image; m_passthrough=false; update(); }
    void setGlassEnabled(bool enabled) { m_glass=enabled; m_backdrop={}; m_passthrough=false; update(); }
    void setPassthrough(const QRect& localRect) {
        if (m_passthrough && m_passRect==localRect) return;
        m_passthrough=true; m_passRect=localRect; m_backdrop={}; update();
    }
protected:
    void paintEvent(QPaintEvent* event) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath shape; shape.addRoundedRect(QRectF(rect()),m_radius,m_radius);
        painter.setClipPath(shape);
        if (m_glass && m_passthrough) {
            // Popup windows are opaque: nothing behind them (header, panels, dialogs) may show through.
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.fillRect(rect(),UI::Theme::color(QColor(18,29,46,255)));
            painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        }
        else if (m_glass && !m_backdrop.isNull()) painter.drawImage(rect(),m_backdrop);
        else {
            QLinearGradient gradient(0,0,0,height());
            gradient.setColorAt(0,UI::Theme::color(28,40,58)); gradient.setColorAt(1,UI::Theme::color(15,23,37));
            if (GlassAppearance::flatPanels) painter.fillRect(rect(),UI::Theme::color(GlassAppearance::flatPanelColor()));
            else painter.fillRect(rect(),gradient);
        }
        painter.end();
        QFrame::paintEvent(event);
    }
private:
    float m_radius; bool m_glass{false},m_passthrough{false}; QImage m_backdrop; QRect m_passRect;
};

// Qt controls retain their normal rendering; their backdrop comes from the D3D canvas.
class GlassSurfaceEffect final : public QGraphicsEffect {
public:
    explicit GlassSurfaceEffect(QWidget* surface, float radius)
        : QGraphicsEffect(surface), widget(surface), cornerRadius(radius) {}
    bool hasBackdrop() const { return !backdrop.isNull(); }
    const QImage& backdropImage() const { return backdrop; }
    void setBackdropRefresh(std::function<void()> refresh) { refreshBackdrop = std::move(refresh); }
    void ensureCurrentBackdrop() {
        if (!widget || !widget->isVisible() || !widget->property("canvasGlassEnabled").toBool() || refreshing) return;
        if (capturedSize == widget->size() && lastBackdropPosition == glassAnchor(widget)) return;
        if (refreshBackdrop) {
            refreshing = true;
            setBackdrop({});
            refreshBackdrop();
            refreshing = false;
        }
    }
    QPointer<QWidget> widget;
    float cornerRadius;
    void setGlassEnabled(bool enabled) {
        if (!widget) return;
        if (!styleCaptured) {
            originalStyle = widget->property("themeSourceStyle").isValid()?widget->property("themeSourceStyle").toString():widget->styleSheet();
            if (widget->objectName().isEmpty()) widget->setObjectName("CanvasGlassSurface");
            styleCaptured = true;
        }
        backdrop = {};
        // The header keeps the captured GPU frame in flat/gradient modes while the shared shimmer is on.
        const bool shimmerOnly=!enabled&&GlassAppearance::shimmerEnabled&&widget->property("flatShimmer").toBool();
        widget->setProperty("canvasGlassEnabled",enabled||shimmerOnly);
        if (auto* menu = dynamic_cast<GlassMenu*>(widget.data())) menu->setGlassEnabled(enabled);
        if (auto* panel = dynamic_cast<GlassPanel*>(widget.data())) panel->setGlassEnabled(enabled);
        // Flat/gradient tool panels still show the captured GPU frame while the shared shimmer is on (it exists only on the GPU).
        if (auto* panel = dynamic_cast<ToolPanelSurface*>(widget.data())) panel->setGlassEnabled(enabled || GlassAppearance::shimmerEnabled);
        if (auto* menu = qobject_cast<QMenu*>(widget.data())) {
            menu->setProperty("menuGlassEnabled",enabled);
            menu->setProperty("menuBackdrop",QImage());
            menu->update();
            return;
        }
        setEnabled(enabled||shimmerOnly);
        widget->setStyleSheet((enabled || shimmerOnly || dynamic_cast<ToolPanelSurface*>(widget.data())) ? originalStyle : originalStyle +
            QString("\nQWidget#%1 { background: %2; }").arg(widget->objectName(),
                GlassAppearance::flatPanels ? GlassAppearance::flatPanelColor().name()
                                            : QStringLiteral("qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #1c283a,stop:1 #0f1725)")));
        widget->update();
    }
    void setBackdrop(const QImage& image) {
        // Unchanged GPU snapshots must not invalidate Qt's backing store and
        // feed another canvas paint back into the demand-driven renderer.
        const QPoint position=widget?glassAnchor(widget):QPoint();
        if(backdrop==image&&lastBackdropPosition==position&&capturedSize==image.size())return;
        lastBackdropPosition=position;capturedSize=image.size();
        backdrop = image;
        if (auto* popup = qobject_cast<QMenu*>(widget.data())) { popup->setProperty("menuBackdrop",image); popup->update(); }
        if (auto* menu = dynamic_cast<GlassMenu*>(widget.data())) menu->setBackdrop(image);
        if (auto* panel = dynamic_cast<GlassPanel*>(widget.data())) panel->setBackdrop(image);
        if (auto* panel = dynamic_cast<ToolPanelSurface*>(widget.data())) panel->setBackdrop(image);
        update();
    }
    // Top-level popups are moved by the compositor before Qt can repaint them,
    // so a copied crop travels with the window. They stay transparent over the
    // canvas and show the live GPU glass beneath, like the test glass panel.
    void setPassthrough(const QRect& localRect) {
        if (!widget) return;
        lastBackdropPosition=glassAnchor(widget);capturedSize=widget->size();
        backdrop={};
        if (auto* panel = dynamic_cast<ToolPanelSurface*>(widget.data())) { panel->setPassthrough(localRect); return; }
        if (auto* panel = dynamic_cast<GlassPanel*>(widget.data())) { panel->setPassthrough(localRect); return; }
        if (widget->property("glassPassthroughRect").toRect()==localRect) return;
        widget->setProperty("glassPassthroughRect",localRect);
        widget->setProperty("menuBackdrop",QImage());
        widget->update();
    }
protected:
    void draw(QPainter* painter) override {
        if (!widget) return;
        ensureCurrentBackdrop();
        painter->save();
        // The D3D snapshot already includes the GPU's rounded glass outline and
        // the unchanged canvas in its corners. Qt cannot repaint that native
        // canvas through a transparent backing-store pixel: clipping the snapshot
        // a second time leaves black corners. Restore the entire captured area.
        const bool nativeCanvas = widget->property("canvasGlassSurface").toBool();
        if (nativeCanvas && !backdrop.isNull())
            painter->drawImage(widget->rect(), backdrop);
        painter->setRenderHint(QPainter::Antialiasing);
        QPainterPath shape;
        shape.addRoundedRect(QRectF(widget->rect()), cornerRadius, cornerRadius);
        painter->setClipPath(shape, Qt::IntersectClip);
        if (!backdrop.isNull()) {
            if (!nativeCanvas) painter->drawImage(widget->rect(), backdrop);
        }
        else painter->fillRect(widget->rect(), UI::Theme::color(22, 32, 48, 210));
        // Ask Qt for its source cache explicitly. drawSource() traverses the
        // controls again on every animated backdrop update. Qt invalidates this
        // pixmap when a real source change occurs (text, hover, focus, layout).
        QPoint sourceOffset;
        const auto controls=sourcePixmap(Qt::LogicalCoordinates,&sourceOffset,QGraphicsEffect::NoPad);
        painter->drawPixmap(sourceOffset,controls);
        painter->restore();
    }
private:
    std::function<void()> refreshBackdrop;
    bool refreshing{false};
    QPoint lastBackdropPosition;
    QSize capturedSize{0,0}; // Same as an empty backdrop's size: no refresh before the first capture.
    QString originalStyle;
    bool styleCaptured{false};
    QImage backdrop;
};
}
