#include <QMenu>
#include <QAbstractButton>
#include "ShortcutRegistry.h"
#include "StyledTooltip.h"
#include "Localization.h"
#include "app/Application.h"
#include <QApplication>
#include <QScreen>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QEvent>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <algorithm>

namespace UI {

static StyledTooltip* s_instance = nullptr;
static bool settingsHoverTooltip(QWidget* widget) {
    for(auto* owner=widget;owner;owner=owner->parentWidget())if(owner->property("settingsHoverTooltips").toBool())return true;
    return false;
}

StyledTooltip* StyledTooltip::instance() {
    if (!s_instance) {
        s_instance = new StyledTooltip(nullptr);
    }
    return s_instance;
}

void StyledTooltip::installGlobalFilter() {
    auto* inst = instance();
    qApp->installEventFilter(inst);
}

void StyledTooltip::removeGlobalFilter() {
    if (s_instance) {
        qApp->removeEventFilter(s_instance);
    }
}

StyledTooltip::StyledTooltip(QWidget* parent)
    : QWidget(parent, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint | Qt::WindowDoesNotAcceptFocus) {
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFocusPolicy(Qt::NoFocus);

    setupUI();

    m_fadeAnim = new QPropertyAnimation(this, "windowOpacity", this);
    m_fadeAnim->setEasingCurve(QEasingCurve::OutCubic);

    connect(m_fadeAnim, &QPropertyAnimation::finished, this, [this]() {
        if (m_isFadingOut) {
            QWidget::hide();
            m_isFadingOut = false;
        }
    });

    m_autoDismissTimer.setSingleShot(true);
    connect(&m_autoDismissTimer, &QTimer::timeout, this, &StyledTooltip::dismiss);
    m_showTimer.setSingleShot(true);
    m_showTimer.setInterval(100);
    connect(&m_showTimer,&QTimer::timeout,this,[this]{
        if(m_pendingForWidget&&(!m_targetWidget||!m_targetWidget->isVisible()||!m_targetWidget->rect().contains(m_targetWidget->mapFromGlobal(QCursor::pos())))){dismiss();return;}
        display(m_currentTitle,m_targetAnchor,m_targetPlacement,m_currentShortcut,m_currentDescription);
        if(m_targetWidget&&settingsHoverTooltip(m_targetWidget)){m_autoDismissTimer.stop();m_hoverGuardTimer.start();}
    });
    m_hoverGuardTimer.setInterval(80);
    connect(&m_hoverGuardTimer,&QTimer::timeout,this,[this]{
        if(!m_targetWidget){m_hoverGuardTimer.stop();return;}
        const auto local=m_targetWidget->mapFromGlobal(QCursor::pos());
        const auto anchor=m_targetWidget->mapToGlobal(QPoint(m_targetWidget->width()/2,0));
        if(anchor!=m_targetAnchor){m_targetAnchor=anchor;move(calculatePosition(size(),anchor,TooltipPlacement::Top));}
    });

    m_scrollTimer.setInterval(40);
    connect(&m_scrollTimer, &QTimer::timeout, this, [this]() {
        if (!m_descViewport || !m_descLabel || m_maxScrollDistance <= 0) {
            m_scrollTimer.stop();
            return;
        }
        if (m_scrollPauseTicks > 0) {
            --m_scrollPauseTicks;
            return;
        }
        m_scrollOffset += m_scrollDirection;
        if (m_scrollOffset >= m_maxScrollDistance) {
            m_scrollOffset = m_maxScrollDistance;
            m_scrollDirection = -1;
            m_scrollPauseTicks = 25; // ~1 sec pause at bottom
        } else if (m_scrollOffset <= 0) {
            m_scrollOffset = 0;
            m_scrollDirection = 1;
            m_scrollPauseTicks = 25; // ~1 sec pause at top
        }
        m_descLabel->move(0, -m_scrollOffset);
    });
}

void StyledTooltip::setupUI() {
    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(10, 10, 10, 10); // Margins for drop shadow
    m_rootLayout->setSizeConstraint(QLayout::SetFixedSize);

    m_containerWidget = new QWidget(this);
    m_containerWidget->setObjectName("tooltipContainer");
    m_containerWidget->setStyleSheet(
        "#tooltipContainer {"
        "  background-color: #171f2c;"
        "  border: 1px solid #334155;"
        "  border-radius: 7px;"
        "}"
    );

    m_shadowEffect = new QGraphicsDropShadowEffect(m_containerWidget);
    m_shadowEffect->setBlurRadius(16);
    m_shadowEffect->setColor(QColor(0, 0, 0, 170));
    m_shadowEffect->setOffset(0, 4);
    m_containerWidget->setGraphicsEffect(m_shadowEffect);

    m_contentRowLayout = new QHBoxLayout(m_containerWidget);
    m_contentRowLayout->setContentsMargins(10, 8, 12, 8);
    m_contentRowLayout->setSpacing(10);
    m_contentRowLayout->setSizeConstraint(QLayout::SetFixedSize);

    m_iconLabel = new QLabel(m_containerWidget);
    m_iconLabel->setStyleSheet("background: transparent; border: none;");
    m_iconLabel->setAlignment(Qt::AlignCenter);
    m_iconLabel->setFixedSize(36, 36);
    m_iconLabel->hide();
    m_contentRowLayout->addWidget(m_iconLabel, 0, Qt::AlignVCenter);

    m_textColLayout = new QVBoxLayout();
    m_textColLayout->setContentsMargins(0, 0, 0, 0);
    m_textColLayout->setSpacing(3);
    m_textColLayout->setSizeConstraint(QLayout::SetFixedSize);

    m_headerLayout = new QHBoxLayout();
    m_headerLayout->setContentsMargins(0, 0, 0, 0);
    m_headerLayout->setSpacing(8);
    m_headerLayout->setSizeConstraint(QLayout::SetFixedSize);

    m_titleLabel = new QLabel(m_containerWidget);
    m_titleLabel->setFont(App::Application::getMainFont(10.5f, QFont::Bold));
    m_titleLabel->setStyleSheet("color: #f8fafc; background: transparent; border: none;");
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_titleLabel->setWordWrap(false);
    m_headerLayout->addWidget(m_titleLabel);

    m_shortcutBadge = new QLabel(m_containerWidget);
    m_shortcutBadge->setFont(App::Application::getMainFont(8.5f, QFont::Bold));
    m_shortcutBadge->setStyleSheet(
        "background-color: rgba(14, 165, 233, 0.12);"
        "color: #38bdf8;"
        "border: 1px solid rgba(56, 189, 248, 0.55);"
        "border-radius: 4px;"
        "padding: 1px 6px;"
    );
    m_shortcutBadge->hide();
    m_headerLayout->addWidget(m_shortcutBadge);

    m_textColLayout->addLayout(m_headerLayout);

    m_descViewport = new QWidget(m_containerWidget);
    m_descViewport->setStyleSheet("background: transparent; border: none;");
    m_descViewport->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_descViewport->hide();

    m_descLabel = new QLabel(m_descViewport);
    m_descLabel->setFont(App::Application::getMainFont(8.2f, QFont::Normal));
    m_descLabel->setStyleSheet("color: #94a3b8; background: transparent; border: none;");
    m_descLabel->setTextFormat(Qt::PlainText);
    m_descLabel->setWordWrap(false);

    m_textColLayout->addWidget(m_descViewport);

    m_contentRowLayout->addLayout(m_textColLayout);
    m_rootLayout->addWidget(m_containerWidget);
}

void StyledTooltip::parseTooltipText(
    const QString& raw,
    QString& outTitle,
    QString& outShortcut,
    QString& outDescription
) {
    outTitle.clear();
    outShortcut.clear();
    outDescription.clear();

    if (raw.isEmpty()) return;

    QString clean = raw.trimmed();

    // Check for multi-line format
    QStringList lines = clean.split('\n');
    QString firstLine = lines.first().trimmed();

    if (lines.size() > 1) {
        QStringList descLines;
        for (int i = 1; i < lines.size(); ++i) {
            QString l = lines[i].trimmed();
            if (!l.isEmpty()) descLines.append(l);
        }
        outDescription = descLines.join('\n');
    }

    // Extract shortcut from [Shortcut] or (Shortcut)
    static QRegularExpression bracketRegex(R"(\[(.*?)\]$)");
    static QRegularExpression parenRegex(R"(\((Ctrl[^\)]*|Shift[^\)]*|Alt[^\)]*|F\d+|[A-Z0-9\+\-\s]+)\)$)", QRegularExpression::CaseInsensitiveOption);

    auto bracketMatch = bracketRegex.match(firstLine);
    if (bracketMatch.hasMatch()) {
        outShortcut = bracketMatch.captured(1).trimmed();
        outTitle = firstLine.left(bracketMatch.capturedStart()).trimmed();
    } else {
        auto parenMatch = parenRegex.match(firstLine);
        if (parenMatch.hasMatch()) {
            outShortcut = parenMatch.captured(1).trimmed();
            outTitle = firstLine.left(parenMatch.capturedStart()).trimmed();
        } else {
            outTitle = firstLine;
        }
    }

    if (outTitle.isEmpty()) {
        outTitle = firstLine;
    }
}

void StyledTooltip::showTooltip(
    const QString& text,
    const QPoint& globalPos,
    TooltipPlacement placement,
    const QString& shortcut,
    const QString& description
) {
    auto* inst = instance();
    if (text.isEmpty() && shortcut.isEmpty() && description.isEmpty()) {
        inst->dismiss();
        return;
    }

    QString t, s, d;
    if (shortcut.isEmpty() && description.isEmpty()) {
        parseTooltipText(text, t, s, d);
    } else {
        t = text;
        s = shortcut;
        d = description;
    }

    if(!s.isEmpty())s=ShortcutRegistry::instance().shortcutForDefault("Холст",s);
    // Keep a stationary tooltip, but move it when an identical label has a new anchor.
    if (!inst->m_targetWidget && inst->m_targetAnchor == globalPos &&
        inst->m_targetPlacement == placement && (inst->m_showTimer.isActive() || (inst->isVisible() && !inst->m_isFadingOut)) &&
        inst->m_currentTitle == t &&
        inst->m_currentShortcut == s &&
        inst->m_currentDescription == d) {
        inst->m_autoDismissTimer.start(8000);
        return;
    }

    inst->m_targetWidget = nullptr;
    inst->m_currentIcon = QIcon();
    inst->m_currentTitle = t;
    inst->m_currentShortcut = s;
    inst->m_currentDescription = d;
    inst->m_targetAnchor = globalPos;
    inst->m_targetPlacement = placement;

    inst->scheduleDisplay();
}

void StyledTooltip::showForWidget(
    QWidget* widget,
    const QString& text,
    TooltipPlacement placement,
    const QString& shortcut,
    const QString& description
) {
    if (!widget) return;
    auto* inst = instance();

    QString t, s, d;
    if (shortcut.isEmpty() && description.isEmpty()) {
        parseTooltipText(text, t, s, d);
    } else {
        t = text;
        s = shortcut;
        d = description;
    }

    s = ShortcutRegistry::instance().tooltipShortcut(widget,s);
    const bool persistent=settingsHoverTooltip(widget);
    if(persistent)placement=TooltipPlacement::Top;

    // If currently showing for this widget and identical content, keep showing smoothly without restart
    if (inst->m_targetWidget == widget && inst->m_targetPlacement == placement && (inst->m_showTimer.isActive() || (inst->isVisible() && !inst->m_isFadingOut)) &&
        inst->m_currentTitle == t &&
        inst->m_currentShortcut == s &&
        inst->m_currentDescription == d) {
        if(persistent){inst->m_autoDismissTimer.stop();inst->m_hoverGuardTimer.start();}
        else inst->m_autoDismissTimer.start(8000);
        return;
    }

    inst->m_targetWidget = widget;

    QPoint anchor;
    if (placement == TooltipPlacement::Left) {
        anchor = widget->mapToGlobal(QPoint(0, widget->height() / 2));
    } else if (placement == TooltipPlacement::Right) {
        anchor = widget->mapToGlobal(QPoint(widget->width(), widget->height() / 2));
    } else if (placement == TooltipPlacement::Top || placement == TooltipPlacement::AboveCursor) {
        anchor = widget->mapToGlobal(QPoint(widget->width() / 2, 0));
    } else if (placement == TooltipPlacement::Bottom || placement == TooltipPlacement::BelowCursor) {
        anchor = widget->mapToGlobal(QPoint(widget->width() / 2, widget->height()));
    } else {
        anchor = QCursor::pos();
    }

    QIcon icon;
    if (auto* btn = qobject_cast<QAbstractButton*>(widget)) {
        icon = btn->icon();
    }
    const QVariant customIconVar = widget->property("tooltipIcon");
    if (customIconVar.isValid() && customIconVar.canConvert<QIcon>()) {
        icon = customIconVar.value<QIcon>();
    }

    inst->m_currentIcon = icon;
    inst->m_currentTitle = t;
    inst->m_currentShortcut = s;
    inst->m_currentDescription = d;
    inst->m_targetAnchor = anchor;
    inst->m_targetPlacement = placement;

    inst->scheduleDisplay();
    if(persistent){inst->m_autoDismissTimer.stop();inst->m_hoverGuardTimer.start();}
    else inst->m_hoverGuardTimer.stop();
}

void StyledTooltip::hideTooltip() {
    if (s_instance) {
        s_instance->dismiss();
    }
}

void StyledTooltip::hideCanvasTooltip() {
    if (s_instance && !s_instance->m_targetWidget) {
        s_instance->dismiss();
    }
}

void StyledTooltip::scheduleDisplay() {
    dismiss();
    m_pendingForWidget=bool(m_targetWidget);
    m_showTimer.start();
}

void StyledTooltip::display(
    const QString& text,
    const QPoint& globalPos,
    TooltipPlacement placement,
    const QString& shortcut,
    const QString& description
) {
    if (m_isDisplaying) return;
    QScopedValueRollback<bool> displaying(m_isDisplaying, true);
    m_isFadingOut = false;
    m_scrollTimer.stop();

    if (!m_currentIcon.isNull()) {
        m_iconLabel->setPixmap(m_currentIcon.pixmap(28, 28));
        m_iconLabel->show();
    } else {
        m_iconLabel->clear();
        m_iconLabel->hide();
    }

    m_titleLabel->setText(UI::I18n::text(text));
    m_titleLabel->setFont(App::Application::getMainFont(10.5f, QFont::Bold));

    if (!shortcut.isEmpty()) {
        m_shortcutBadge->setText(shortcut);
        m_shortcutBadge->setFont(App::Application::getMainFont(8.5f, QFont::Bold));
        m_shortcutBadge->show();
    } else {
        m_shortcutBadge->hide();
    }

    const QString localizedDesc = UI::I18n::text(description).trimmed();
    if (!localizedDesc.isEmpty()) {
        const QString singleLineDesc = localizedDesc.section('\n', 0, 0).trimmed();
        m_descLabel->setText(singleLineDesc);
        m_descLabel->setFont(App::Application::getMainFont(8.2f, QFont::Normal));
        m_descLabel->adjustSize();

        // Check if description fits within a standard width or needs scrolling
        const int textWidth = m_descLabel->fontMetrics().horizontalAdvance(singleLineDesc);
        const int viewportWidth = qBound(180, textWidth, 280);
        const int textHeight = m_descLabel->fontMetrics().height();

        m_descViewport->setFixedSize(viewportWidth, textHeight);
        m_descViewport->show();

        if (textWidth > viewportWidth) {
            // Description overflow: configure vertical smooth ping-pong scrolling
            m_descLabel->setWordWrap(true);
            m_descLabel->setFixedWidth(viewportWidth);
            m_descLabel->adjustSize();
            const int totalHeight = m_descLabel->sizeHint().height();
            if (totalHeight > textHeight) {
                m_maxScrollDistance = totalHeight - textHeight;
                m_scrollOffset = 0;
                m_scrollDirection = 1;
                m_scrollPauseTicks = 35; // ~1.4s initial pause
                m_descLabel->move(0, 0);
                m_scrollTimer.start();
            } else {
                m_descLabel->move(0, 0);
                m_maxScrollDistance = 0;
            }
        } else {
            m_descLabel->setWordWrap(false);
            m_descLabel->resize(viewportWidth, textHeight);
            m_descLabel->move(0, 0);
            m_maxScrollDistance = 0;
        }
    } else {
        m_descViewport->hide();
        m_maxScrollDistance = 0;
    }

    // Force layout recalculation to shrink background strictly to current text bounds
    m_headerLayout->invalidate();
    m_textColLayout->invalidate();
    m_contentRowLayout->invalidate();
    m_rootLayout->invalidate();
    m_containerWidget->adjustSize();
    adjustSize();

    QPoint targetPos = calculatePosition(size(), globalPos, placement);
    move(targetPos);

    if (!isVisible()) {
        setWindowOpacity(0.0);
        QWidget::show();
        QWidget::raise();
    }

    m_fadeAnim->stop();
    m_fadeAnim->setDuration(120);
    m_fadeAnim->setStartValue(windowOpacity());
    m_fadeAnim->setEndValue(0.98);
    m_fadeAnim->start();

    m_autoDismissTimer.start(8000);
}

void StyledTooltip::dismiss() {
    m_showTimer.stop();m_autoDismissTimer.stop();m_hoverGuardTimer.stop();m_scrollTimer.stop();

    if (!isVisible() || m_isFadingOut) {
        return;
    }

    m_isFadingOut = true;
    m_fadeAnim->stop();
    m_fadeAnim->setDuration(90);
    m_fadeAnim->setStartValue(windowOpacity());
    m_fadeAnim->setEndValue(0.0);
    m_fadeAnim->start();
}

QPoint StyledTooltip::calculatePosition(const QSize& tipSize, const QPoint& anchor, TooltipPlacement placement) {
    QScreen* screen = QGuiApplication::screenAt(anchor);
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }

    QRect screenGeom = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
    int margin = 8;
    int tw = tipSize.width();
    int th = tipSize.height();

    int targetX = anchor.x();
    int targetY = anchor.y();

    // Safe offsets to ensure cursor NEVER intersects tooltip window (including shadow margins)
    const int cursorGapY = 14;
    const int cursorGapX = 14;

    switch (placement) {
        case TooltipPlacement::Left: {
            targetX = anchor.x() - tw - cursorGapX;
            if (targetX < screenGeom.left() + margin) targetX = anchor.x() + cursorGapX;
            targetY = anchor.y() - th / 2;
            break;
        }
        case TooltipPlacement::Right: {
            targetX = anchor.x() + cursorGapX;
            if (targetX + tw > screenGeom.right() - margin) targetX = anchor.x() - tw - cursorGapX;
            targetY = anchor.y() - th / 2;
            break;
        }
        case TooltipPlacement::Top:
        case TooltipPlacement::AboveCursor: {
            targetX = anchor.x() - tw / 2;
            targetY = anchor.y() - th - cursorGapY;
            if (targetY < screenGeom.top() + margin) targetY = anchor.y() + cursorGapY + 8;
            break;
        }
        case TooltipPlacement::Bottom:
        case TooltipPlacement::BelowCursor: {
            targetX = anchor.x() - tw / 2;
            targetY = anchor.y() + cursorGapY + 8;
            if (targetY + th > screenGeom.bottom() - margin) targetY = anchor.y() - th - cursorGapY;
            break;
        }
        case TooltipPlacement::Auto:
        default: {
            // Default preferred placement is Above Cursor if space allows, else Below
            if (anchor.y() - th - cursorGapY >= screenGeom.top()) {
                targetX = anchor.x() - tw / 2;
                targetY = anchor.y() - th - cursorGapY;
            } else {
                targetX = anchor.x() - tw / 2;
                targetY = anchor.y() + cursorGapY + 8;
            }
            break;
        }
    }

    // Boundary constraints within the active screen
    if (targetX < screenGeom.left() + margin) {
        targetX = screenGeom.left() + margin;
    }
    if (targetX + tw > screenGeom.right() - margin) {
        targetX = screenGeom.right() - margin - tw;
    }
    if (targetY < screenGeom.top() + margin) {
        targetY = screenGeom.top() + margin;
    }
    if (targetY + th > screenGeom.bottom() - margin) {
        targetY = screenGeom.bottom() - margin - th;
    }

    return QPoint(targetX, targetY);
}

void StyledTooltip::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    // Translucent background handled by child container
}

bool StyledTooltip::eventFilter(QObject* watched, QEvent* event) {
    if (m_isDisplaying) return QObject::eventFilter(watched, event);
    auto* widget = qobject_cast<QWidget*>(watched);
    if (!widget) {
        return QObject::eventFilter(watched, event);
    }

    if(auto* menu=qobject_cast<QMenu*>(widget);menu && event->type()==QEvent::MouseMove) {
        auto* mouse=static_cast<QMouseEvent*>(event);if(auto* action=menu->actionAt(mouse->position().toPoint());action && !action->isSeparator()) {
            const auto id=action->property("shortcutCommand").toString();
            if(const auto* command=ShortcutRegistry::instance().command(id))showTooltip(command->title,mouse->globalPosition().toPoint(),TooltipPlacement::Top,ShortcutRegistry::instance().badge(id));
        }else dismiss();
    }
    switch (event->type()) {
        case QEvent::Enter:
        case QEvent::ToolTip: {
            const QString tipText = widget->toolTip();
            if (!tipText.isEmpty()) {
                TooltipPlacement place = TooltipPlacement::Auto;
                for (auto* owner = widget; owner; owner = owner->parentWidget()) {
                    const QString preference = owner->property("tooltipPlacement").toString();
                    if (preference == "Left") place = TooltipPlacement::Left;
                    else if (preference == "Right") place = TooltipPlacement::Right;
                    else if (preference == "Top") place = TooltipPlacement::Top;
                    else if (preference == "Bottom") place = TooltipPlacement::Bottom;
                    else continue;
                    break;
                }
                showForWidget(widget, tipText, place);
                if (event->type() == QEvent::ToolTip) return true;
            }
            break;
        }

        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::Wheel: {
            if(m_targetWidget && settingsHoverTooltip(m_targetWidget))break;
            dismiss();
            break;
        }

        case QEvent::Hide:
        case QEvent::Leave: {
            if (m_targetWidget == widget) {
                // Verify that the mouse cursor has truly left the widget geometry
                QPoint localPos = widget->mapFromGlobal(QCursor::pos());
                if (event->type() == QEvent::Hide || !widget->rect().contains(localPos)) {
                    m_targetWidget = nullptr;
                    dismiss();
                }
            }
            break;
        }

        default:
            break;
    }

    return QObject::eventFilter(watched, event);
}

} // namespace UI
