#pragma once
#include <QWidget>
#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QPushButton>
#include <QVector>
#include <QPointer>
class QPlainTextEdit;
class QGridLayout;
class QTimer;class QShortcut;class QVariantAnimation;class QGraphicsOpacityEffect;
namespace QuickCanvas {
class CaptureOverlayWidget : public QWidget {
    Q_OBJECT
public:
    explicit CaptureOverlayWidget(QWidget* parent=nullptr);
    ~CaptureOverlayWidget() override;
    void attachClipboardHub(QWidget* hub);
    void reportHistoryResult(bool saved,const QString& error={});
    // Shows the "Image to text" action; hosts that handle imageToTextRequested enable it.
    void setImageToTextEnabled(bool enabled);
    // Shows the "Save" action (saves the selection to the default screenshot folder); hosts handling regionSaved enable it.
    void setSaveEnabled(bool enabled);
    // Shows the "Settings" button; hosts handling settingsRequested enable it.
    void setSettingsEnabled(bool enabled);
    // Hosts that show the HUB in another process drive the toggle state themselves.
    void setHubChecked(bool checked);
    // Global rectangle for the HUB window: right next to the selection frame, clear of both toolbars.
    QRect hubGeometry(QSize desired) const;
    // Prompt Modifier styled tooltips above the buttons, for processes without the application-wide tooltip.
    void setBuiltInTooltips(bool enabled);
    void startCapture();
    void startCapture(const QImage& image,const QRect& geometry);
    QImage resultImage() const;
    QRect selection() const { return m_state.area; }
    QRect magnifierRect() const;
signals:
    void regionCaptured(const QImage& image);
    void regionCopied(const QImage& image);
    void regionSaved(const QImage& image);
    void settingsRequested();
    void overlayHidden();
    // The panels vanish while the frame is moved and come back at the new place (hosts move their own HUB the same way).
    void panelsHidden();
    void panelsPlaced();
    void captureCancelled();
    void clipboardHistoryRequested(const QImage& image);
    void clipboardHubRequested();
    void imageToTextRequested(const QImage& image);
protected:
    void paintEvent(QPaintEvent*) override;
    void hideEvent(QHideEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;
private:
    // New tools are appended so stored shortcut ids (capture.tool0..) keep their meaning.
    enum class Tool { Move, Rectangle, Arrow, Line, Pencil, Text, FilledRectangle, Eyedropper, SizeRectangle, NgonCrop };
    static constexpr int kToolCount=10;
    // N-gon crop: points are placed inside the selection; the result is cropped to the polygon and the
    // pixels outside it are filled from the neighbouring inside pixels (as in the Image Input frames).
    QVector<QPointF> m_draft;
    void finishNgon();
    void arrangeTools();
    QVector<QWidget*> m_toolWidgets;
    QGridLayout* m_toolGrid{};
    QPushButton* m_columnsButton{};
    bool m_twoColumns{false};
    Tool m_toolBeforePick{Tool::Rectangle};
    void setColor(const QColor& color);
    void pickColorAt(const QPoint& point);
    void chooseColor(QWidget* anchor);
    struct Mark {Tool tool; QPainterPath path; QPointF first,last; QColor color; qreal width; QString text; int textSize{24};};
    struct State {QRect area; QVector<Mark> marks; QVector<QPointF> polygon;};
    State m_state,m_before;
    QVector<State> m_undo,m_redo;
    QImage m_backgroundImage;
    QWidget* m_toolbar{};
    QWidget* m_drawingToolbar{};
    QPushButton *m_colorButton{},*m_strokeButton{},*m_textSizeButton{};
    QVariantAnimation* m_panelFade{};QGraphicsOpacityEffect *m_actionsOpacity{},*m_drawingOpacity{};
    qreal m_panelOpacity=1;bool m_panelsSuppressed=false;
    void setPanelOpacity(qreal opacity);void fadePanelsOut();void revealPanels();
    QPushButton *m_undoButton{},*m_redoButton{},*m_historyButton{},*m_hubButton{},*m_textButton{},*m_saveButton{},*m_settingsButton{};
    QPointer<QWidget> m_clipboardHub;
    bool m_builtInTooltips{false};
    QWidget* m_tooltip{};
    QPointer<QWidget> m_tooltipTarget;
    QTimer* m_tooltipTimer{};
    void showTooltip(QWidget* button);
    void hideTooltip();
    QSize m_hubSize;
    bool m_hubOpen=false,m_placingHub=false;
    void placeClipboardHub();
    void detachClipboardHub();
    QVector<QPushButton*> m_tools;
    QPlainTextEdit* m_textEditor{};
    QWidget* m_textFrame{};  // movable / resizable frame around the text editor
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
    void fitTextFrame(bool again = true);
    void cancelCapture();
    void dismiss(bool restoreFocus);
    quintptr m_previousForeground{};
};
}
