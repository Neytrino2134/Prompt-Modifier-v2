#pragma once

#include <QWidget>
#include <QImage>
#include <QPoint>
#include <memory>

namespace QuickCanvas {

class MiniImageViewer : public QWidget {
    Q_OBJECT

public:
    explicit MiniImageViewer(const QImage& image, const QString& title = "Viewer", QWidget* parent = nullptr);
    ~MiniImageViewer() override = default;

    void setImage(const QImage& image);
    QImage getImage() const { return m_image; }

    void setAlwaysOnTop(bool enable);
    bool isAlwaysOnTop() const { return m_alwaysOnTop; }

    void setClickThrough(bool enable);
    bool isClickThrough() const { return m_clickThrough; }

    void setViewerOpacity(double opacity);
    double getViewerOpacity() const { return m_opacity; }

signals:
    void openInEditorRequested(const QImage& image);
    void closed(MiniImageViewer* viewer);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void updateWindowFlags();

    QImage m_image;
    QString m_title;
    double m_zoom{1.0};
    QPointF m_panOffset{0, 0};
    int m_rotation{0};
    bool m_flipH{false};
    bool m_flipV{false};

    bool m_alwaysOnTop{true};
    bool m_clickThrough{false};
    double m_opacity{1.0};

    bool m_isWindowDragging{false};
    bool m_isPanning{false};
    QPoint m_dragStartPos;
};

} // namespace QuickCanvas
