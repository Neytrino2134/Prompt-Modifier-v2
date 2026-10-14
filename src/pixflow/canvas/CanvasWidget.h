#pragma once

#include <QWidget>
#include <QTimer>
#include <memory>
#include "CanvasRenderer.h"
#include "../document/Document.h"
#include "../tools/ToolManager.h"

namespace QuickCanvas {

class FloatingQuickToolbar;

class CanvasWidget : public QWidget {
    Q_OBJECT

public:
    explicit CanvasWidget(ToolManager* toolManager, QWidget* parent = nullptr);
    ~CanvasWidget() override = default;

    void setDocument(std::shared_ptr<Document> doc);
    std::shared_ptr<Document> getDocument() const { return m_doc; }

    double getZoom() const { return m_zoom; }
    void setZoom(double zoom);
    void zoomToFit();
    void zoomToActual(); // 100%

    QPointF getPanOffset() const { return m_panOffset; }
    void setPanOffset(const QPointF& offset);

    // Coordinate conversions
    QPointF screenToDoc(const QPoint& screenPos) const;
    QPoint docToScreen(const QPointF& docPos) const;

signals:
    void zoomChanged(double zoom);
    void mousePositionChanged(const QPoint& docPos);

protected:
    void paintEvent(QPaintEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void updateCursor();
    void updateQuickToolbarPosition();

    std::shared_ptr<Document> m_doc;
    ToolManager* m_toolManager;
    CanvasRenderer m_renderer;

    double m_zoom{1.0};
    QPointF m_panOffset{0, 0};

    bool m_isPanning{false};
    bool m_spacePressed{false};
    QPoint m_lastMousePos;

    // Dolly Zoom state
    bool m_isZoomDolly{false};
    QPoint m_dollyStartPos;
    double m_dollyStartZoom{1.0};
    QPointF m_dollyAnchorDocPos;

    QTimer m_marchingAntsTimer;
    int m_marchingAntsPhase{0};
};

} // namespace QuickCanvas
