#include "UiDesign.h"
#include "AppHeader.h"
#include "VectorIcons.h"
#include "Application.h"
#include <QMenu>
#include <QAction>
#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
#include <QWindow>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

AppHeader::AppHeader(QWidget *parent) : QWidget(parent) {
    setObjectName("AppHeader");
    setProperty("tooltipPlacement", "Bottom");
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(Design::buttons()+"#AppHeader { background:transparent;border-bottom:1px solid #304962; } QPushButton {padding:0;} QLabel {color:#b8d2f0;background:transparent;}");

    setupUi();

    connect(&m_timerRefresh, &QTimer::timeout, this, &AppHeader::updateTimerDisplay);
    m_timerRefresh.setInterval(50); // 20 FPS timer update

    connect(&m_toastTimer, &QTimer::timeout, this, &AppHeader::onToastTimeout);
    m_toastTimer.setSingleShot(true);

    auto *appInstance = qobject_cast<App::Application *>(qApp);
    if (appInstance) {
        connect(appInstance, &App::Application::fontChanged, this, &AppHeader::updateTitleFont);
    }
}

void AppHeader::updateTitleFont() {
    if (m_logoLabel) {
        m_logoLabel->setFont(App::Application::getTitleFont(16.0f, QFont::Bold));
        m_logoLabel->setText(
            QString("<span style=\"font-family:'%1'; color:#ffffff; font-size:16px; "
                    "font-weight:700;\">Prompt</span><span style=\"font-family:'%1'; color:#00d2ff; "
                    "font-size:16px; font-weight:700;\">Modifier</span> <span style=\"font-family:'%1'; "
                    "color:#38bdf8; font-size:13px; font-weight:600;\">2</span>")
                .arg(App::Application::getTitleFontFamily()));
    }
}

void AppHeader::setupUi() {
    m_mainLayout = new QVBoxLayout(this);
    m_mainLayout->setSizeConstraint(QLayout::SetNoConstraint);
    m_mainLayout->setContentsMargins(12, 10, 12, 10);
    m_mainLayout->setSpacing(8);

    createRow1Titlebar();
    createRow2StatusLine();
    createRow3Toolbar();
}

} // namespace UI
