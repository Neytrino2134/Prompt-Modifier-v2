#include "app/Localization.h"
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <QWidget>
#include <QImage>
#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QResizeEvent>
#include <algorithm>
#include <cmath>
#include <functional>

namespace UI {
// Retain original pixels; paint only the visible area rather than allocate a
// potentially enormous scaled pixmap on every input event.
class ImageViewerCanvas : public QWidget {
public:
    enum class Tool { Hand, Magnifier };
    enum class FitMode { Fill, ActualSizeOrFit };
    explicit ImageViewerCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName("imageViewerCanvas");
        setFocusPolicy(Qt::StrongFocus);
        setTool(Tool::Hand);
    }
    std::function<void(double)> zoomChanged;
    void setImage(const QImage& image, FitMode mode = FitMode::Fill) {
        m_image = image;
        fitImage(mode);
    }
    double zoom() const { return m_zoom; }
    QPointF imagePoint(QPointF point) const { return (point - m_offset) / m_zoom; }
    QRectF imageRect() const { return {m_offset, QSizeF(m_image.size()) * m_zoom}; }
    void setTool(Tool tool) {
        m_tool = tool;
        setCursor(tool == Tool::Hand ? Qt::OpenHandCursor : Qt::CrossCursor);
    }
    void fit() { fitImage(FitMode::Fill); }
    void zoomFromImageCenter(double scale) {
        // Keep the image's center fixed, including after a hand-pan.
        zoomAt(scale, imageRect().center());
    }
    void zoomAt(double scale, QPointF anchor) {
        const QPointF source = imagePoint(anchor);
        m_fit = false;
        m_zoom = std::clamp(scale, 0.0001, 20.0);
        m_offset = anchor - source*m_zoom;
        changed();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#080d16"));
        if (m_image.isNull()) {
            p.setPen(QColor("#94a3b8"));
            p.drawText(rect(), Qt::AlignCenter, UI::I18n::text("Image unavailable"));
            return;
        }
        p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 1.0);
        // A dark checkerboard makes transparent source pixels visible.
        QPixmap tile(32, 32);
        tile.fill(QColor("#1b2433"));
        {QPainter t(&tile); t.fillRect(16, 0, 16, 16, QColor("#273245")); t.fillRect(0, 16, 16, 16, QColor("#273245"));}
        const QRectF visible = imageRect().intersected(QRectF(rect()));
        p.setBrushOrigin(imageRect().topLeft());
        p.fillRect(visible, QBrush(tile));
        p.translate(m_offset);
        p.scale(m_zoom, m_zoom);
        p.drawImage(QPointF(0, 0), m_image);
    }
    void resizeEvent(QResizeEvent* e) override {
        if (m_fit) fitImage(m_fitMode);
        else if (e->oldSize().isValid()) {
            m_offset += QPointF(e->size().width()-e->oldSize().width(),
                                e->size().height()-e->oldSize().height())/2;
        }
        QWidget::resizeEvent(e);
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button()!=Qt::LeftButton && e->button()!=Qt::MiddleButton) return;
        setFocus();
        m_dragging = true;
        m_pan = m_tool == Tool::Hand || e->button()==Qt::MiddleButton;
        m_start = e->position(); m_startOffset = m_offset;
        m_startZoom = m_zoom; m_startSource = imagePoint(m_start);
        m_fit = false;
        if (m_pan) setCursor(Qt::ClosedHandCursor);
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (!m_dragging) return;
        if (m_pan) { m_offset = m_startOffset + e->position()-m_start; update(); }
        else {
            m_zoom = std::clamp(m_startZoom*std::exp((e->position().x()-m_start.x())/160.0), 0.0001, 20.0);
            m_offset = m_start - m_startSource*m_zoom;
            changed();
        }
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button()!=Qt::LeftButton && e->button()!=Qt::MiddleButton) return;
        m_dragging = false; setTool(m_tool); e->accept();
    }
    void wheelEvent(QWheelEvent* e) override {
        double delta = e->pixelDelta().isNull() ? e->angleDelta().y()/120.0*48 : e->pixelDelta().y();
        if (delta==0) delta = e->pixelDelta().isNull() ? e->angleDelta().x()/120.0*48 : e->pixelDelta().x();
        if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) {
            m_fit = false;
            m_offset += (e->modifiers() & Qt::ControlModifier) ? QPointF(delta,0) : QPointF(0,delta);
            update();
        } else zoomAt(m_zoom*std::exp(delta/48.0*std::log(1.15)), e->position());
        e->accept();
    }
private:
    void fitImage(FitMode mode) {
        m_fit = true;
        m_fitMode = mode;
        if (m_image.isNull()) { update(); return; }
        const bool actualSize = mode == FitMode::ActualSizeOrFit;
        const int padding = actualSize ? 0 : 32;
        const double scale = std::min(std::max(1, width() - padding) / double(m_image.width()),
                                      std::max(1, height() - padding) / double(m_image.height()));
        m_zoom = std::clamp(scale, 0.0001, actualSize ? 1.0 : 20.0);
        m_offset = center() - QPointF(m_image.width(), m_image.height()) * (m_zoom / 2);
        changed();
    }
    QPointF center() const { return QPointF(width()/2.0,height()/2.0); }
    void changed() { update(); if (zoomChanged) zoomChanged(m_zoom); }
    QImage m_image;
    double m_zoom = 1, m_startZoom = 1;
    QPointF m_offset, m_start, m_startOffset, m_startSource;
    Tool m_tool = Tool::Hand;
    FitMode m_fitMode = FitMode::Fill;
    bool m_fit = true, m_dragging = false, m_pan = false;
};
}
