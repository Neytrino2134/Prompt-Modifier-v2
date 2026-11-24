#pragma once
#include <QWidget>
#include <QPointF>
#include "../canvas/NodeEntity.h"

class QVariantAnimation;

namespace UI {

// Hold-Tab pie menu: an inner ring of node groups (the dock's groups) and, around the hovered
// group, an outer arc of its nodes. Releasing Tab over a node adds it where the menu opened.
// A translucent popup window like Quick Search: the desktop compositor blends it over the
// D3D canvas, so the canvas swap chain never repaints under it and nothing flickers.
class NodePieMenu : public QWidget {
    Q_OBJECT
public:
    explicit NodePieMenu(QWidget* parent = nullptr);
    void showAt(const QPoint& screenPos, const Canvas::Point2D& worldPos);

signals:
    void nodeChosen(Canvas::NodeKind kind, const Canvas::Point2D& worldPos);

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

private:
    void updateHover(const QPointF& local);
    void commit();
    double groupAngle(int group) const;   // centre angle of a group sector, degrees, 0 = up, clockwise
    double nodeAngle(int group, int node) const;

    Canvas::Point2D m_worldPos;
    int m_group{-1};        // expanded group (stays while the pointer moves out to its nodes)
    int m_hoverGroup{-1};
    int m_hoverNode{-1};
    double m_open{0};       // 0..1 appear animation
    double m_ring{0};       // 0..1 node arc reveal
    QVariantAnimation* m_openAnim{nullptr};
    QVariantAnimation* m_ringAnim{nullptr};
    // Another group expands only after the pointer rests on it briefly, so a diagonal path
    // to a node that crosses a neighbouring group sector keeps the current node arc open.
    class QTimer* m_switchTimer{nullptr};
    int m_pendingGroup{-1};
    void expandGroup(int group);
};

} // namespace UI
