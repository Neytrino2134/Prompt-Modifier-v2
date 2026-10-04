#pragma once
#include <QWidget>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include "../canvas/NodeEntity.h"

namespace UI {
class CanvasWidget;
class NodeHeaderOverlay final : public QWidget {
    Q_OBJECT
public:
    explicit NodeHeaderOverlay(CanvasWidget* canvas);
    void attach(std::shared_ptr<Canvas::NodeEntity> node);
    void syncGeometry();
    void beginRename();
    void finishRename(bool accept = true);
    std::shared_ptr<Canvas::NodeEntity> attachedNode() const { return m_node; }
signals:
    void renameRequested(std::shared_ptr<Canvas::NodeEntity> node, QString title);
    void collapseRequested(std::shared_ptr<Canvas::NodeEntity> node);
    void deleteRequested(std::shared_ptr<Canvas::NodeEntity> node);
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
private:
    void forwardMouse(QMouseEvent* event);
    CanvasWidget* m_canvas;
    std::shared_ptr<Canvas::NodeEntity> m_node;
    QLabel* m_title;
    QLineEdit* m_titleEditor;
    QToolButton *m_collapse, *m_rename, *m_delete;
    float m_styleZoom{-1};
    bool m_renaming{false}, m_iconCollapsed{false};
    QString m_background;
};
}
