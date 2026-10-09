#pragma once
#include <QWidget>
#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QPushButton>
#include <QVector>
class QPlainTextEdit;
class QShortcut;
namespace QuickCanvas {
class CaptureOverlayWidget : public QWidget {
    Q_OBJECT
public:
    explicit CaptureOverlayWidget(QWidget* parent=nullptr);
    void startCapture();
    void startCapture(const QImage& image,const QRect& geometry);
    QImage resultImage() const;
    QRect selection() const { return m_state.area; }
    QRect magnifierRect() const;
signals:
    void regionCaptured(const QImage& image);
    void regionCopied(const QImage& image);
    void captureCancelled();
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;
private:
    enum class Tool { Move, Rectangle, Arrow, Line, Pencil, Text };
    struct Mark {Tool tool; QPainterPath path; QPointF first,last; QColor color; qreal width; QString text; int textSize{24};};
    struct State {QRect area; QVector<Mark> marks;};
    State m_state,m_before;
    QVector<State> m_undo,m_redo;
    QImage m_backgroundImage;
    QWidget* m_toolbar{};
    QPushButton *m_undoButton{},*m_redoButton{};
    QVector<QPushButton*> m_tools;
    QPlainTextEdit* m_textEditor{};
    QVector<QShortcut*> m_shortcuts;
    QPointF m_textAnchor;
    int m_textSize{24};
    Tool m_tool{Tool::Move};
    QColor m_color{255,90,80}; qreal m_width{3};
    QPoint m_start,m_hover;
    int m_edges{}; bool m_dragging{},m_drawing{},m_initial{};
    Mark m_preview;
    int edgeAt(const QPoint&) const;
    void placeToolbar();
    void record(); void undo(); void redo(); void complete(bool copy);
    void drawMark(QPainter&,const Mark&) const;
    void setTool(Tool);
    void beginText(const QPoint&,const QSize& size = {});
    void finishText(bool apply);
    void cancelCapture();
    void dismiss(bool restoreFocus);
    quintptr m_previousForeground{};
};
}
