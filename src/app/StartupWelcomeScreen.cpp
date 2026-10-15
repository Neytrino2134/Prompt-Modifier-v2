#include "StartupWelcomeScreen.h"

#include "Application.h"
#include "SettingsDialog.h"
#include <QGraphicsDropShadowEffect>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QShowEvent>
#include <QVBoxLayout>
#include <cmath>

namespace UI {

StartupWelcomeScreen::StartupWelcomeScreen(bool canResume, QWidget *parent)
    : QDialog(parent) {
    setObjectName("startupWelcomeScreen");
    setWindowTitle("Welcome to Prompt Modifier 2");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog);
    setModal(true);
    setMouseTracking(true);
    setAttribute(Qt::WA_StyledBackground, false);
    resize(1280, 780);
    setMinimumSize(940, 650);
    setupUi(canResume);
    m_clock.start();
    m_animation.setInterval(45);
    connect(&m_animation, &QTimer::timeout, this, qOverload<>(&QWidget::update));
}

void StartupWelcomeScreen::setupUi(bool canResume) {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(34, 24, 34, 34);
    root->setSpacing(0);

    auto *top = new QHBoxLayout;
    auto *edition = new QLabel("PROMPT MODIFIER 2  ·  NATIVE GPU EDITION", this);
    edition->setStyleSheet("color:#66839d;font-size:11px;font-weight:700;letter-spacing:2px;");
    top->addWidget(edition);
    top->addStretch();
    auto *version = new QLabel("v0.1.0", this);
    version->setStyleSheet("color:#70dff5;border:1px solid #176985;border-radius:6px;padding:5px 9px;");
    top->addWidget(version);
    root->addLayout(top);
    root->addStretch(2);

    auto *logo = new QLabel("P", this);
    logo->setAlignment(Qt::AlignCenter);
    logo->setFixedSize(72, 72);
    logo->setFont(App::Application::getTitleFont(34, QFont::Black));
    logo->setStyleSheet("color:white;background:#078fc1;border:2px solid #22dcff;border-radius:18px;");
    auto *shadow = new QGraphicsDropShadowEffect(logo);
    shadow->setBlurRadius(34);
    shadow->setColor(QColor(0, 207, 255, 150));
    shadow->setOffset(0, 4);
    logo->setGraphicsEffect(shadow);
    root->addWidget(logo, 0, Qt::AlignHCenter);

    auto *welcome = new QLabel("WELCOME TO", this);
    welcome->setAlignment(Qt::AlignCenter);
    welcome->setStyleSheet("color:#4fdfff;font-size:12px;font-weight:800;letter-spacing:5px;margin-top:18px;");
    root->addWidget(welcome);
    auto *title = new QLabel("<span style='color:#f7fbff'>Prompt</span> <span style='color:#18a9dd'>Modifier</span>", this);
    title->setTextFormat(Qt::RichText);
    title->setAlignment(Qt::AlignCenter);
    title->setFont(App::Application::getTitleFont(48, QFont::Black));
    root->addWidget(title);
    auto *flow = new QLabel("IDEAS  IN  FLOW", this);
    flow->setAlignment(Qt::AlignCenter);
    flow->setStyleSheet("color:#36d8f5;font-size:13px;font-weight:800;letter-spacing:5px;margin-top:4px;");
    root->addWidget(flow);
    auto *tagline = new QLabel("IMAGINE  •  CONNECT  •  ENHANCE  •  CREATE", this);
    tagline->setAlignment(Qt::AlignCenter);
    tagline->setStyleSheet("color:#91a6ba;font-size:11px;font-weight:700;letter-spacing:3px;margin:14px;");
    root->addWidget(tagline);

    m_apiState = new QPushButton(this);
    m_apiState->setObjectName("welcomeApiState");
    m_apiState->setCursor(Qt::PointingHandCursor);
    m_apiState->setFixedHeight(32);
    connect(m_apiState, &QPushButton::clicked, this, &StartupWelcomeScreen::openApiSettings);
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
    connect(resume, &QPushButton::clicked, this, [this] { m_action = Action::Resume; accept(); });
    root->addSpacing(26);
    root->addWidget(resume, 0, Qt::AlignHCenter);

    auto *startNew = new QPushButton("＋  Start New Canvas", this);
    startNew->setObjectName("welcomeStartNew");
    startNew->setCursor(Qt::PointingHandCursor);
    startNew->setStyleSheet(buttonStyle);
    connect(startNew, &QPushButton::clicked, this, [this] { m_action = Action::StartNew; accept(); });
    root->addSpacing(10);
    root->addWidget(startNew, 0, Qt::AlignHCenter);

    auto *settings = new QPushButton("⚙  API Settings", this);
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
}

void StartupWelcomeScreen::openApiSettings() {
    SettingsDialog settings(this);
    settings.openApiPage();
    settings.exec();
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
            ? "QPushButton{color:#61edbd;background:#0a302d;border:0;border-radius:15px;padding:0 14px;font-weight:700;}QPushButton:hover{background:#105047;}"
            : "QPushButton{color:#f3c875;background:#302817;border:0;border-radius:15px;padding:0 14px;font-weight:700;}QPushButton:hover{background:#4b3d1d;}");
}

QList<QRectF> StartupWelcomeScreen::backgroundNodes() const {
    const qreal w = width(), h = height();
    return {{-25, h * .17, 180, 78}, {w * .05, h * .45, 150, 92}, {w * .08, h * .72, 175, 72},
            {w - 168, h * .16, 190, 92}, {w - 205, h * .43, 175, 82}, {w - 180, h * .70, 205, 88}};
}

void StartupWelcomeScreen::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient bg(0, 0, width(), height());
    bg.setColorAt(0, QColor("#07131f"));
    bg.setColorAt(.52, QColor("#081a2a"));
    bg.setColorAt(1, QColor("#050d17"));
    p.fillRect(rect(), bg);
    p.setPen(QColor(18, 70, 94, 100));
    for (int y = 18; y < height(); y += 24)
        for (int x = 18; x < width(); x += 24)
            p.drawPoint(x, y);

    const auto nodes = backgroundNodes();
    const qreal phase = (m_clock.elapsed() % 1800) / 1800.0;
    for (int i = 0; i < nodes.size(); ++i) {
        const auto r = nodes[i];
        const bool hover = i == m_hoveredNode;
        const QPointF target(width() / 2.0 + (i % 2 ? 175 : -175), height() * .49);
        const QPointF source = i < 3 ? QPointF(r.right(), r.center().y()) : QPointF(r.left(), r.center().y());
        QPainterPath path(source);
        const qreal bend = i < 3 ? 90 : -90;
        path.cubicTo(source + QPointF(bend, 0), target - QPointF(bend, 0), target);
        p.setPen(QPen(QColor(0, 190, 226, 75), 1.5));
        p.drawPath(path);
        if (i == int(phase * nodes.size()) % nodes.size()) {
            p.setPen(QPen(QColor(83, 230, 255, 220), 5, Qt::SolidLine, Qt::RoundCap));
            p.drawPoint(path.pointAtPercent(std::fmod(phase * nodes.size(), 1.0)));
        }
        if (hover) {
            p.save();
            p.setClipRect(r.adjusted(-18, -18, 18, 18));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 205, 238, 25));
            p.drawRoundedRect(r.adjusted(-14, -14, 14, 14), 22, 22);
            p.setBrush(QColor(0, 205, 238, 38));
            p.drawRoundedRect(r.adjusted(-7, -7, 7, 7), 18, 18);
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
    p.setPen(QPen(QColor("#194058"), 1));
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
    QDialog::mouseMoveEvent(event);
}

void StartupWelcomeScreen::leaveEvent(QEvent *event) {
    m_hoveredNode = -1;
    setProperty("hoveredBackgroundNode", -1);
    update();
    QDialog::leaveEvent(event);
}

void StartupWelcomeScreen::showEvent(QShowEvent *event) {
    m_clock.restart();
    m_animation.start();
    QDialog::showEvent(event);
}

void StartupWelcomeScreen::hideEvent(QHideEvent *event) {
    m_animation.stop();
    QDialog::hideEvent(event);
}

} // namespace UI
