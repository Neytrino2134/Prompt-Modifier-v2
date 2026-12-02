#pragma once
#include "GlbPreviewSession.h"
#include <QWidget>

namespace ModelViewer {
class GlbViewport final : public QWidget {
    Q_OBJECT
public:
    explicit GlbViewport(QWidget* parent = nullptr);
    void setSource(const QString& path, bool reload = false);
    void setBackground(const QColor& color);
    const QImage& frame() const { return m_preview.frame(); }
    double zoom() const;
    void setZoom(double zoom);
    void resetView();
signals:
    void zoomChanged(double zoom);
protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void wheelEvent(QWheelEvent*) override;
private:
    void refresh();
    GlbPreviewSession m_preview;
    Services::GlbRenderOptions m_options;
    QPointF m_last;
    bool m_dragging{false}, m_panning{false}, m_panMoved{false};
};
}
