#pragma once

#include <QWidget>
#include <QLabel>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGraphicsDropShadowEffect>
#include <QPropertyAnimation>
#include <QTimer>
#include <QPointer>
#include <QPoint>
#include <QString>

namespace UI {

enum class TooltipPlacement {
    Auto,
    AboveCursor,
    BelowCursor,
    Left,
    Right,
    Top,
    Bottom
};

class StyledTooltip : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal windowOpacity READ windowOpacity WRITE setWindowOpacity)

public:
    explicit StyledTooltip(QWidget* parent = nullptr);
    ~StyledTooltip() override = default;

    static StyledTooltip* instance();
    static void installGlobalFilter();
    static void removeGlobalFilter();

    static void showTooltip(
        const QString& text,
        const QPoint& globalPos,
        TooltipPlacement placement = TooltipPlacement::Auto,
        const QString& shortcut = "",
        const QString& description = ""
    );

    static void showForWidget(
        QWidget* widget,
        const QString& text,
        TooltipPlacement placement = TooltipPlacement::Auto,
        const QString& shortcut = "",
        const QString& description = ""
    );

    static void hideTooltip();
    static void hideCanvasTooltip();

    bool isShowingForWidget() const { return m_targetWidget != nullptr; }

    void display(
        const QString& text,
        const QPoint& globalPos,
        TooltipPlacement placement,
        const QString& shortcut,
        const QString& description
    );

    void dismiss();

    static void parseTooltipText(
        const QString& raw,
        QString& outTitle,
        QString& outShortcut,
        QString& outDescription
    );

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void setupUI();
    void scheduleDisplay();
    QPoint calculatePosition(const QSize& tipSize, const QPoint& anchor, TooltipPlacement placement);

    QWidget* m_containerWidget{nullptr};
    QVBoxLayout* m_rootLayout{nullptr};
    QHBoxLayout* m_contentRowLayout{nullptr};
    QVBoxLayout* m_textColLayout{nullptr};
    QHBoxLayout* m_headerLayout{nullptr};
    QLabel* m_iconLabel{nullptr};
    QLabel* m_titleLabel{nullptr};
    QLabel* m_shortcutBadge{nullptr};
    QWidget* m_descViewport{nullptr};
    QLabel* m_descLabel{nullptr};

    QGraphicsDropShadowEffect* m_shadowEffect{nullptr};
    QPropertyAnimation* m_fadeAnim{nullptr};
    QTimer m_autoDismissTimer;
    QTimer m_showTimer;
    bool m_pendingForWidget{false};
    QTimer m_hoverGuardTimer;

    QTimer m_scrollTimer;
    int m_scrollOffset{0};
    int m_scrollDirection{1};
    int m_scrollPauseTicks{0};
    int m_maxScrollDistance{0};

    QPoint m_targetAnchor;
    TooltipPlacement m_targetPlacement{TooltipPlacement::Auto};
    QIcon m_currentIcon;
    QString m_currentTitle;
    QString m_currentShortcut;
    QString m_currentDescription;
    QPointer<QWidget> m_targetWidget;

    bool m_isFadingOut{false};
    bool m_isDisplaying{false};
};

} // namespace UI
