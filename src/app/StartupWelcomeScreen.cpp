#include "ConfirmDialog.h"
#include "StartupWelcomeScreen.h"
#include <QSvgRenderer>
#include <QPainter>
#include <QWindow>

#include "Application.h"
#include "ApiKeysWindow.h"
#include "Localization.h"
#include "VectorIcons.h"
#include <QGraphicsDropShadowEffect>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QVariantAnimation>
#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <algorithm>
#include <QVariantAnimation>
#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <algorithm>
#include <QSettings>
#include <QShowEvent>
#include <QVBoxLayout>
#include <cmath>

namespace UI {

// The background is always opaque; content fades in, then the effects; leaving runs in reverse.
static qreal stageProgress(qreal t, qreal from, qreal to) { return std::clamp((t - from) / (to - from), 0.0, 1.0); }

void StartupWelcomeScreen::setProgress(qreal t) {
    m_t = t;
    const qreal contentAlpha = stageProgress(t, .05, .50);
    m_contentFx->setEnabled(contentAlpha < 1.0);
    m_contentFx->setOpacity(contentAlpha);
    update();
}

void StartupWelcomeScreen::playIntro() {
    m_closing = false;
    m_stage.stop();
    m_stage.setDuration(1000);
    m_stage.setStartValue(m_t);
    m_stage.setEndValue(1.0);
    m_stage.start();
}

void StartupWelcomeScreen::dismissAnimated() {
    m_closing = true;
    setAttribute(Qt::WA_TransparentForMouseEvents, true); // clicks reach the canvas while it fades
    m_stage.stop();
    m_stage.setDuration(1000);
    m_stage.setStartValue(m_t);
    m_stage.setEndValue(0.0);
    m_stage.start();
}
StartupWelcomeScreen::StartupWelcomeScreen(bool canResume, QWidget *parent)
    : QWidget(parent) {
    setObjectName("startupWelcomeScreen");
    setWindowTitle("Welcome to Prompt Modifier 2");
    setWindowFlags(Qt::Widget);
    setMouseTracking(true);
    setAttribute(Qt::WA_StyledBackground, false);
    resize(1280, 780);
    if (parent) {
        setGeometry(parent->rect());
        parent->installEventFilter(this);
    }
    setupUi(canResume);
    // Fixed scatter of ambient shapes, only visible when the window is larger than the composed layout.
    QRandomGenerator random(20260);
    for (int i = 0; i < 46; ++i)
        m_decor.append({i % 3, random.generateDouble(), random.generateDouble(),
                        i % 3 == 2 ? 6 + random.generateDouble() * 9 : 70 + random.generateDouble() * 70,
                        random.generateDouble() * 6.283});
    installEventFilter(this);
    m_clock.start();
    m_animation.setTimerType(Qt::PreciseTimer);
    m_animation.setInterval(16);
    connect(&m_animation, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    m_stage.setEasingCurve(QEasingCurve::Linear);
    connect(&m_stage, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) { setProgress(value.toReal()); });
    connect(&m_stage, &QVariantAnimation::finished, this, [this] {
        if (m_closing) {
            hide();
            deleteLater();
        } else {
            m_contentFx->setEnabled(false);
        }
    });
    setProgress(0);
}

void StartupWelcomeScreen::setupUi(bool canResume) {
    // All widgets live in one pane so the content layer can fade apart from background and effects.
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_content = new QWidget(this);
    m_content->setMouseTracking(true);
    outer->addWidget(m_content);
    m_contentFx = new QGraphicsOpacityEffect(m_content);
    m_contentFx->setEnabled(false);
    m_content->setGraphicsEffect(m_contentFx);
    auto *root = new QVBoxLayout(m_content);
    root->setContentsMargins(34, 24, 34, 34);
    root->setSpacing(0);

    auto *top = new QHBoxLayout;
    auto *edition = new QLabel("PROMPT MODIFIER 2  ·  NATIVE GPU EDITION", this);
    edition->setStyleSheet("color:#66839d;font-size:11px;font-weight:700;letter-spacing:2px;");
    top->addWidget(edition);
    top->addStretch();
    auto *version = new QLabel("v0.1.0", this);
    version->setStyleSheet("color:#70dff5;background:#0a2233;border:0;border-radius:6px;padding:0 10px;");
    version->setFixedHeight(28);
    version->setAlignment(Qt::AlignCenter);
    top->setSpacing(8);
    top->addWidget(version);
    auto *languageButton = new QPushButton(I18n::Controller::instance().language(), this);
    languageButton->setObjectName("welcomeLanguage");
    languageButton->setFixedSize(46, 28);
    languageButton->setToolTip("Toggle Language (RU / EN)");
    languageButton->setCursor(Qt::PointingHandCursor);
    languageButton->setProperty("i18nKeepText", true);
    languageButton->setStyleSheet("QPushButton{border:0;border-radius:6px;color:#70dff5;background:#0a2233;font-weight:700;}"
                                  "QPushButton:hover{background:#176080;color:white;}");
    connect(languageButton, &QPushButton::clicked, this, [languageButton] {
        auto &controller = I18n::Controller::instance();
        controller.setLanguage(controller.language() == "RU" ? "EN" : "RU");
        languageButton->setText(controller.language());
    });
    top->addWidget(languageButton);
    const auto windowButton = [this, top](const QString &text, const QString &tip, auto action) {
        auto *button = new QPushButton(text, this);
        button->setFixedSize(30, 28);
        button->setToolTip(tip);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet("QPushButton{border:0;border-radius:6px;color:#a9bfd2;background:#122536;}"
                             "QPushButton:hover{background:#24516a;color:white;}");
        connect(button, &QPushButton::clicked, this, action);
        top->addWidget(button);
    };
    windowButton("−", "Minimize", [this] { window()->showMinimized(); });
    windowButton("□", "Maximize / restore", [this] {
        if (window()->isMaximized()) window()->showNormal(); else window()->showMaximized();
    });
    windowButton("×", "Close", [this] { window()->close(); });
    root->addLayout(top);
    root->addStretch(2);

    auto *logo = new QLabel(this);
    logo->setObjectName("welcomeLogo");
    // Transparent P2 mark (vector, no background tile and no glow), rendered at the screen density.
    {
        const qreal ratio = std::max<qreal>(1.0, devicePixelRatioF());
        QPixmap mark(int(92 * ratio), int(92 * ratio));
        mark.fill(Qt::transparent);
        {
            QPainter painter(&mark);
            QSvgRenderer renderer(QStringLiteral(":/icons/p2.svg"));
            renderer.render(&painter, QRectF(0, 0, mark.width(), mark.height()));
            // Tint the whole mark with the colour of "Modifier 2" in the title below.
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(mark.rect(), QColor("#18a9dd"));
        }
        mark.setDevicePixelRatio(ratio);
        logo->setPixmap(mark);
    }
    logo->setAlignment(Qt::AlignCenter);
    logo->setFixedSize(92, 92);
    logo->setFont(App::Application::getTitleFont(34, QFont::Black));
    logo->setStyleSheet("background:transparent;border:0;");    root->addWidget(logo, 0, Qt::AlignHCenter);

    auto *welcome = new QLabel("WELCOME TO", this);
    welcome->setAlignment(Qt::AlignCenter);
    welcome->setStyleSheet("color:#4fdfff;font-size:12px;font-weight:800;letter-spacing:5px;margin-top:18px;");
    root->addWidget(welcome);
    // Large display text is drawn from the glyph outlines: QLabel text at this size gets ClearType, which
    // leaves coloured fringes and hard stair steps. Filled paths are smoothed evenly in both directions.
    auto *title = new QLabel(this);
    title->setObjectName("welcomeTitle");
    title->setAccessibleName("Prompt Modifier 2");
    title->setProperty("i18nKeepText", true);
    title->setAlignment(Qt::AlignCenter);
    {
        QFont font = App::Application::getTitleFont(48, QFont::Black);
        font.setHintingPreference(QFont::PreferNoHinting);
        const QFontMetricsF metrics(font);
        const QString first = QStringLiteral("Prompt "), second = QStringLiteral("Modifier 2");
        const qreal split = metrics.horizontalAdvance(first), width = split + metrics.horizontalAdvance(second) + 4;
        const qreal ratio = std::max<qreal>(1.0, devicePixelRatioF());
        QPixmap text(int(std::ceil(width * ratio)), int(std::ceil(metrics.height() * ratio)));
        text.setDevicePixelRatio(ratio);
        text.fill(Qt::transparent);
        {
            QPainter painter(&text);
            painter.setRenderHint(QPainter::Antialiasing);
            const auto draw = [&](qreal x, const QString &word, const QColor &color) {
                QPainterPath path;
                path.addText(QPointF(x, metrics.ascent()), font, word);
                path.setFillRule(Qt::WindingFill); // variable fonts have overlapping contours
                painter.fillPath(path, color);
            };
            draw(2, first, QColor("#f7fbff"));
            draw(2 + split, second, QColor("#18a9dd"));
        }
        title->setPixmap(text);
    }
    root->addWidget(title);
    auto *flow = new QLabel("IDEAS  IN  FLOW", this);
    flow->setAlignment(Qt::AlignCenter);
    flow->setStyleSheet("color:#36d8f5;font-size:13px;font-weight:800;letter-spacing:5px;margin-top:4px;");
    root->addWidget(flow);
    auto *tagline = new QLabel("IMAGINE  •  CONNECT  •  ENHANCE  •  CREATE", this);
    m_slogan=tagline;
    tagline->setObjectName("welcomeSlogan");
    tagline->setAlignment(Qt::AlignCenter);
    tagline->setStyleSheet("color:#91a6ba;background:#0a2233;border:1px solid #176985;border-radius:10px;"
                          "font-size:11px;font-weight:700;letter-spacing:3px;padding:10px 18px;margin:10px 0;");
    root->addWidget(tagline,0,Qt::AlignHCenter);

    m_apiState = new QLabel(this);
    m_apiState->setObjectName("welcomeApiState");
    m_apiState->setAlignment(Qt::AlignCenter);
    m_apiState->setFixedHeight(32);
    root->addWidget(m_apiState, 0, Qt::AlignHCenter);
    refreshApiState();

    const auto buttonStyle = QStringLiteral(
        "QPushButton{min-width:430px;max-width:430px;min-height:52px;border-radius:12px;"
        "font-size:15px;font-weight:800;color:#edfaff;border:0;background:#142a3d;}"
        "QPushButton:hover{background:#1c4762;}"
        "QPushButton:disabled{color:#52697c;background:#0c1825;}");
    auto *resume = new QPushButton(canResume ? "Resume previous workspace   →" : "No previous workspace", this);
    resume->setObjectName("welcomeResume");
    resume->setCursor(canResume ? Qt::PointingHandCursor : Qt::ArrowCursor);
    resume->setEnabled(canResume);
    resume->setStyleSheet(buttonStyle +
                          "QPushButton:enabled{background:#078fbe;}QPushButton:enabled:hover{background:#11b4dc;}");
    connect(resume, &QPushButton::clicked, this, [this] { choose(Action::Resume); });
    root->addSpacing(26);
    root->addWidget(resume, 0, Qt::AlignHCenter);

    auto *startNew = new QPushButton("＋  Start New Canvas", this);
    startNew->setObjectName("welcomeStartNew");
    startNew->setCursor(Qt::PointingHandCursor);
    startNew->setStyleSheet(buttonStyle);
    // A previous workspace exists: starting a new canvas discards it, so ask first.
    connect(startNew, &QPushButton::clicked, this, [this, canResume] {
        if (canResume && !confirmAction(this, I18n::text("Start new canvas"),
                                        I18n::text("The previous workspace will be lost. Start a new canvas anyway?"),
                                        I18n::text("Start new")))
            return;
        choose(Action::StartNew);
    });
    root->addSpacing(10);
    root->addWidget(startNew, 0, Qt::AlignHCenter);

    auto *settings = new QPushButton("API Settings", this);
    settings->setIcon(VectorIcons::get(IconType::SettingsGear, 18, "#a9bfd2", "#e8fbff", "#e8fbff"));
    settings->setIconSize(QSize(18, 18));
    settings->setObjectName("welcomeApiSettings");
    settings->setCursor(Qt::PointingHandCursor);
    settings->setFixedHeight(34);
    settings->setStyleSheet(
        "QPushButton{color:#a9bfd2;background:#122536;border:0;border-radius:9px;"
        "padding:0 18px;font-weight:700;}QPushButton:hover{color:#e8fbff;background:#176080;}");
    connect(settings, &QPushButton::clicked, this, &StartupWelcomeScreen::openApiSettings);
    root->addSpacing(12);
    root->addWidget(settings, 0, Qt::AlignHCenter);
    root->addStretch(2);
    // Layout labels span the width; let decorative areas pass pointer events
    // through to the background graph instead of masking its hit regions.
    for (auto *label : findChildren<QLabel *>())
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
    // The welcome screen keeps its cyan Classic look whatever theme is active.
    setProperty("themeFixedColors", true);
    for (auto *child : findChildren<QWidget *>())
        child->setProperty("themeFixedColors", true);
}

void StartupWelcomeScreen::choose(Action action) {
    m_action = action;
    if (!m_deferredDismiss)
        hide();
    emit actionSelected();
}

bool StartupWelcomeScreen::eventFilter(QObject *watched, QEvent *event) {
    if(watched==this&&event->type()==QEvent::MouseButtonPress) {
        const auto* mouse=static_cast<QMouseEvent*>(event);
        if(mouse->button()==Qt::LeftButton) {
            // A click on a background node sends an impulse down its wire instead of moving the window.
            const auto nodes=backgroundNodes();
            for(int i=0;i<nodes.size();++i)
                if(nodes[i].contains(mouse->position())) {
                    m_pulses.append({i,m_clock.elapsed()});
                    update();
                    return true;
                }
        }
        const auto edge=rect().adjusted(8,4,-8,-8);
        if(!window()->isMaximized()&&!edge.contains(mouse->position().toPoint()))return QWidget::eventFilter(watched,event); // window-edge resize
        if(mouse->button()==Qt::LeftButton) {
            // Arm a move instead of starting it: a system move loop would swallow the second click of a double click.
            m_dragArmed=true;
            m_dragOrigin=mouse->globalPosition().toPoint();
            return true;
        }
    }
    if(watched==this&&event->type()==QEvent::MouseButtonRelease)
        m_dragArmed=false;
    if(watched==this&&event->type()==QEvent::MouseButtonDblClick) {
        const auto* mouse=static_cast<QMouseEvent*>(event);
        if(mouse->button()==Qt::LeftButton) {
            const auto nodes=backgroundNodes();
            for(const auto& node:nodes)
                if(node.contains(mouse->position()))return true;
            m_dragArmed=false;
            if(window()->isMaximized())window()->showNormal();else window()->showMaximized();
            return true;
        }
    }
    if(watched==this&&event->type()==QEvent::MouseMove&&m_dragArmed) {
        const auto* mouse=static_cast<QMouseEvent*>(event);
        if((mouse->globalPosition().toPoint()-m_dragOrigin).manhattanLength()>=5&&(mouse->buttons()&Qt::LeftButton)) {
            m_dragArmed=false;
            auto* top=window();
            if(top->isMaximized()) {
                // Dragging a maximized window restores it under the cursor first.
                const qreal ratio=mouse->position().x()/std::max(1,width());
                const QPoint cursor=mouse->globalPosition().toPoint();
                top->showNormal();
                QTimer::singleShot(0,top,[top,ratio,cursor] {
                    top->move(cursor.x()-int(ratio*top->width()),cursor.y()-16);
                    if(top->windowHandle())top->windowHandle()->startSystemMove();
                });
            } else if(top->windowHandle()) {
                top->windowHandle()->startSystemMove();
            }
            return true;
        }
    }
    if (watched == parentWidget() && event->type() == QEvent::Resize) {
        setGeometry(parentWidget()->rect());
        raise();
        QTimer::singleShot(0, this, [this] { if (isVisible()) raise(); });
    }
    return QWidget::eventFilter(watched, event);
}

void StartupWelcomeScreen::openApiSettings() {
    ApiKeysWindow window(this);
    window.exec();
    refreshApiState();
}

void StartupWelcomeScreen::refreshApiState() {
    QSettings settings("PromptModifier2", "PromptModifierApp");
    const bool configured = !settings.value("gemini_api_key").toString().trimmed().isEmpty() ||
                            !settings.value("openai_api_key").toString().trimmed().isEmpty() ||
                            !settings.value("tripo_api_key").toString().trimmed().isEmpty();
    m_apiState->setText(configured ? "●  API provider configured" : "○  Configure an API provider");
    m_apiState->setStyleSheet(
        configured
            ? "QLabel{color:#61edbd;background:#0a302d;border:0;border-radius:15px;padding:0 14px;font-weight:700;}"
            : "QLabel{color:#f3c875;background:#302817;border:0;border-radius:15px;padding:0 14px;font-weight:700;}");
}

QList<QRectF> StartupWelcomeScreen::backgroundNodes() const {
    // Layout is composed for at most 1280x780 and stays centered, so a larger window does not stretch it.
    const qreal w = std::min<qreal>(width(), 1280), h = std::min<qreal>(height(), 780);
    const qreal ox = (width() - w) / 2, oy = (height() - h) / 2;
    QList<QRectF> nodes{{-25, h * .17, 180, 78}, {w * .05, h * .45, 150, 92}, {w * .08, h * .72, 175, 72},
                        {w - 168, h * .16, 190, 92}, {w - 205, h * .43, 175, 82}, {w - 180, h * .70, 205, 88}};
    for (auto &node : nodes)
        node.translate(ox, oy);
    return nodes;
}

void StartupWelcomeScreen::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(1.0);
    QLinearGradient bg(0, 0, width(), height());
    bg.setColorAt(0, QColor("#07131f"));
    bg.setColorAt(.52, QColor("#081a2a"));
    bg.setColorAt(1, QColor("#050d17"));
    p.fillRect(rect(), bg);
    p.setPen(QColor(18, 70, 94, 100));
    for (int y = 18; y < height(); y += 24)
        for (int x = 18; x < width(); x += 24)
            p.drawPoint(x, y);

    p.setOpacity(stageProgress(m_t, .45, 1.0));
    // Translucent windows, image tiles and sparkles drift gently in the space outside the central layout.
    {
        const QRectF keepOut(QRectF(0, 0, 1280, 780).translated((width() - 1280) / 2., (height() - 780) / 2.).adjusted(-20, -20, 20, 20));
        const qreal seconds = m_clock.elapsed() / 1000.0;
        for (const auto &d : m_decor) {
            const qreal bob = std::sin(seconds * .6 + d.phase) * 5;
            const QPointF at(d.u * width(), d.v * height() + bob);
            if (d.kind == 2) {
                if (keepOut.contains(at)) continue;
                const qreal twinkle = .5 + .5 * std::sin(seconds * 1.4 + d.phase);
                const qreal s = d.size * (.75 + .25 * twinkle);
                QPainterPath star;
                star.moveTo(at.x(), at.y() - s);
                star.quadTo(at.x(), at.y(), at.x() + s, at.y());
                star.quadTo(at.x(), at.y(), at.x(), at.y() + s);
                star.quadTo(at.x(), at.y(), at.x() - s, at.y());
                star.quadTo(at.x(), at.y(), at.x(), at.y() - s);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(110, 225, 250, int(40 + 90 * twinkle)));
                p.drawPath(star);
                continue;
            }
            const QRectF box(at.x(), at.y(), d.size * (d.kind ? 1.0 : 1.5), d.size);
            if (keepOut.intersects(box)) continue;
            p.setPen(QPen(QColor(0, 190, 226, 46), 1));
            p.setBrush(QColor(9, 30, 45, 70));
            p.drawRoundedRect(box, 10, 10);
            if (d.kind == 0) { // window: title bar with dots, content lines
                p.drawLine(QPointF(box.left(), box.top() + 16), QPointF(box.right(), box.top() + 16));
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0, 190, 226, 70));
                for (int dot = 0; dot < 3; ++dot)
                    p.drawEllipse(QPointF(box.left() + 11 + dot * 9, box.top() + 8), 2.2, 2.2);
                p.setPen(QPen(QColor(59, 203, 230, 40), 1));
                p.drawLine(QPointF(box.left() + 12, box.top() + 32), QPointF(box.right() - 18, box.top() + 32));
                p.drawLine(QPointF(box.left() + 12, box.top() + 42), QPointF(box.right() - 40, box.top() + 42));
            } else { // image tile: sun and mountains
                const QRectF art = box.adjusted(10, 10, -10, -10);
                QPainterPath hills;
                hills.moveTo(art.left(), art.bottom());
                hills.lineTo(art.left() + art.width() * .35, art.top() + art.height() * .45);
                hills.lineTo(art.left() + art.width() * .55, art.top() + art.height() * .7);
                hills.lineTo(art.left() + art.width() * .72, art.top() + art.height() * .38);
                hills.lineTo(art.right(), art.bottom());
                hills.closeSubpath();
                p.setPen(QPen(QColor(59, 203, 230, 48), 1));
                p.setBrush(QColor(0, 190, 226, 22));
                p.drawPath(hills);
                p.drawEllipse(QPointF(art.right() - art.width() * .2, art.top() + art.height() * .22), art.width() * .08, art.width() * .08);
            }
        }
    }

    const auto nodes = backgroundNodes();
    const QRectF slogan=m_slogan?QRectF(m_slogan->geometry()).adjusted(0,10,0,-10):QRectF();
    const qreal phase = (m_clock.elapsed() % 7000) / 7000.0;
    for (int i = 0; i < nodes.size(); ++i) {
        const auto r = nodes[i];
        const bool hover = i == m_hoveredNode;
        const QPointF target(i<3?slogan.left():slogan.right(),slogan.top()+slogan.height()*(i%3+1)/4.);
        const QPointF source = i < 3 ? QPointF(r.right(), r.center().y()) : QPointF(r.left(), r.center().y());
        QPainterPath path(source);
        const qreal bend = i < 3 ? 90 : -90;
        path.cubicTo(source + QPointF(bend, 0), target - QPointF(bend, 0), target);
        p.setPen(QPen(QColor(0, 190, 226, 75), 1.5));
        // An open wire must never inherit a node's solid brush: QPainter
        // otherwise fills the curve's implicit closing polygon across the UI.
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        {
            const auto t = std::fmod(phase + i / qreal(nodes.size()), 1.0);
            p.setPen(QPen(QColor(83, 230, 255,int(220*std::sin(3.141592653589793*t))),5,Qt::SolidLine,Qt::RoundCap));
            p.drawPoint(path.pointAtPercent(path.percentAtLength(path.length() * t)));
        }
        // Impulses launched by clicking this node travel its wire with a bright head and a short tail.
        for (int k = m_pulses.size() - 1; k >= 0; --k) {
            const auto age = m_clock.elapsed() - m_pulses[k].start;
            if (age > 1100) { m_pulses.removeAt(k); continue; }
            if (m_pulses[k].node != i) continue;
            const qreal t = age / 1100.0, eased = t * t * (3 - 2 * t);
            for (int tail = 0; tail < 6; ++tail) {
                const qreal tt = std::max(0.0, eased - tail * 0.018);
                const QPointF at = path.pointAtPercent(tt);
                const qreal fade = (1 - tail / 6.0) * (1 - t * t);
                QRadialGradient glow(at, 15 - tail);
                glow.setColorAt(0, QColor(235, 252, 255, int(255 * fade)));
                glow.setColorAt(.28, QColor(90, 230, 255, int(210 * fade)));
                glow.setColorAt(1, QColor(0, 190, 226, 0));
                p.setPen(Qt::NoPen);
                p.setBrush(glow);
                p.drawEllipse(at, 15 - tail, 15 - tail);
            }
        }
        if (hover) {
            // Bloom that follows the node outline: wide faint strokes layered under narrower brighter ones.
            p.save();
            p.setBrush(Qt::NoBrush);
            for (int layer = 0; layer < 8; ++layer) {
                const qreal width = 26 - layer * 3;
                p.setPen(QPen(QColor(0, 205, 238, 9 + layer * 4), width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawRoundedRect(r, 14, 14);
            }
            p.restore();
        }
        p.setPen(QPen(QColor(0, 201, 235, hover ? 235 : 105), hover ? 2 : 1));
        p.setBrush(QColor(9, 30, 45, hover ? 245 : 190));
        p.drawRoundedRect(r, 14, 14);
        p.setPen(QColor(59, 203, 230, hover ? 210 : 90));
        p.drawRoundedRect(r.adjusted(15, 17, -15, -31), 6, 6);
        p.drawLine(r.left() + 16, r.bottom() - 20, r.right() - 35, r.bottom() - 20);
        p.drawLine(r.left() + 16, r.bottom() - 12, r.right() - 55, r.bottom() - 12);
    }
    p.setOpacity(1.0);
    p.setPen(QPen(QColor("#194058"), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}

void StartupWelcomeScreen::mouseMoveEvent(QMouseEvent *event) {
    const auto nodes = backgroundNodes();
    int next = -1;
    for (int i = 0; i < nodes.size(); ++i)
        if (nodes[i].contains(event->position())) { next = i; break; }
    if (next != m_hoveredNode) {
        m_hoveredNode = next;
        setProperty("hoveredBackgroundNode", next);
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void StartupWelcomeScreen::leaveEvent(QEvent *event) {
    m_hoveredNode = -1;
    setProperty("hoveredBackgroundNode", -1);
    update();
    QWidget::leaveEvent(event);
}

void StartupWelcomeScreen::showEvent(QShowEvent *event) {
    if (!m_introPlayed) {
        m_introPlayed = true;
        playIntro();
    }
    m_clock.restart();
    m_animation.start();
    QWidget::showEvent(event);
}

void StartupWelcomeScreen::hideEvent(QHideEvent *event) {
    m_animation.stop();
    QWidget::hideEvent(event);
}

} // namespace UI
