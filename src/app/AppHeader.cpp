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
    setStyleSheet("#AppHeader {"
                  "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #161f2f, stop:0.6 #111824, "
                  "stop:1 #0c121c);"
                  "  border-bottom: 1px solid #222f42;"
                  "  border-top-left-radius: 9px;"
                  "  border-top-right-radius: 9px;"
                  "}"
                  "QPushButton {"
                  "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #223046, stop:0.12 #1e2a3c, "
                  "stop:1 #141c29);"
                  "  color: #cbd5e1;"
                  "  border: 1px solid #28374d;"
                  "  border-radius: 6px;"
                  "  padding: 0px;"
                  "  font-size: 11px;"
                  "  font-weight: 600;"
                  "}"
                  "QPushButton:hover {"
                  "  background: #0096c7;"
                  "  color: #ffffff;"
                  "  border: 1px solid #38bdf8;"
                  "}"
                  "QPushButton:pressed {"
                  "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #0284c7, stop:1 #0369a1);"
                  "  color: #ffffff;"
                  "  border-color: #38bdf8;"
                  "}"
                  "QLabel { color: #cbd5e1; }");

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
        m_logoLabel->setFont(App::Application::getTitleFont(13.5f, QFont::Bold));
        m_logoLabel->setText(
            QString("<span style=\"font-family:'%1'; color:#ffffff; font-size:13.5px; "
                    "font-weight:700;\">Prompt</span><span style=\"font-family:'%1'; color:#00d2ff; "
                    "font-size:13.5px; font-weight:700;\">Modifier</span> <span style=\"font-family:'%1'; "
                    "color:#38bdf8; font-size:11px; font-weight:600;\">2</span>")
                .arg(App::Application::getTitleFontFamily()));
    }
}

void AppHeader::setupUi() {
    m_mainLayout = new QVBoxLayout(this);
    m_mainLayout->setContentsMargins(10, 6, 10, 6);
    m_mainLayout->setSpacing(5);

    createRow1Titlebar();
    createRow2StatusLine();
    createRow3Toolbar();
}

} // namespace UI
