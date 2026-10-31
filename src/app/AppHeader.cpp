#include "HeaderAppearance.h"
#include "HeaderActionRow.h"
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
    setCursor(Qt::SizeAllCursor);
    for(auto* button:findChildren<QAbstractButton*>())button->setCursor(Qt::PointingHandCursor);
    new HeaderAppearance::Observer(this,[this] {
        const int size=HeaderAppearance::size();
        m_mainLayout->setContentsMargins(12,6,12,6);m_mainLayout->setSpacing(4);
        for(auto* row:{m_row1Widget,m_row2Widget,m_row3Widget}) {
            row->setFixedHeight(row==m_row3Widget?qMax(28,size+4):size+4);
            if(row->layout())row->layout()->setSpacing(2);
        }
        for(auto* b:findChildren<QPushButton*>()) {
            if(dynamic_cast<HeaderModuleButton*>(b) || (m_tabsBar && m_tabsBar->isAncestorOf(b)) || b==m_statusToggleBtn)continue;
            HeaderAppearance::button(b,b->text().isEmpty() || b==m_langBtn);
        }
        if(m_statusToggleBtn) {  // compact eye: smaller than the regular header buttons
            const int eye=qMax(20,size-12);
            m_statusToggleBtn->setFixedSize(eye,eye);m_statusToggleBtn->setIconSize(QSize(qMax(12,eye-12),qMax(12,eye-12)));
            // Neutral hover / pressed colours: the eye never turns blue.
            m_statusToggleBtn->setStyleSheet(QString("QPushButton {background:transparent;border:0;padding:0;border-radius:%1px;}"
                                                     "QPushButton:hover {background:#17253a;} QPushButton:pressed {background:#1c2c44;}").arg(HeaderAppearance::radius()));
        }
        for(auto* box:{m_realtimeStatusBox,m_batchStatusBox}) {
            box->setFixedHeight(size);
            if(box->layout())box->layout()->setContentsMargins(8,0,8,0);
        }
        // The poll button sits inside the batch module, so it stays smaller than it.
        if(m_pollBatchBtn) {
            const int inner=qMax(14,size-10);
            m_pollBatchBtn->setFixedSize(inner,inner);m_pollBatchBtn->setIconSize(QSize(qMax(10,inner-10),qMax(10,inner-10)));
            m_pollBatchBtn->setStyleSheet(Design::buttons()+QString("QPushButton {padding:0;border-radius:%1px;}").arg(qMax(3,HeaderAppearance::radius()-2)));
        }
        if(auto* version=findChild<QLabel*>("headerVersionLabel")) {
            version->setFixedHeight(size);
            version->setStyleSheet(QString("background:#182232;color:#9ca3af;border:1px solid #28374d;border-radius:%1px;padding:0 10px;font-size:%2px;font-family:'Consolas',monospace;").arg(HeaderAppearance::radius()).arg(size==18?10:11));
        }
        if(m_tabsBar)m_tabsBar->setFixedHeight(size);
        for(auto* label:{m_systemStatusLabel,m_timerDisplayLabel,m_fpsDisplayLabel,m_autoSaveLabel,m_canvasMessageLabel,m_canvasInfoLabel}) {
            label->setFixedHeight(size);
            label->setStyleSheet(Design::badge(label==m_canvasMessageLabel?"#38bdf8":"#a6bdd7")+QString("padding:0 8px;border-radius:%1px;font-size:%2px;").arg(HeaderAppearance::radius()).arg(size==18?10:12));
        }
        for(auto* label:{m_timerDisplayLabel,m_fpsDisplayLabel}) {label->setAlignment(Qt::AlignCenter);label->ensurePolished();}
        m_fpsDisplayLabel->setFixedWidth(m_fpsDisplayLabel->fontMetrics().horizontalAdvance("999 FPS")+28);
        m_timerDisplayLabel->setFixedWidth(m_timerDisplayLabel->fontMetrics().horizontalAdvance("999.99s")+28);
        for(auto* label:{m_realtimePulseDot,m_batchPulseDot}) {
            label->setFixedSize(HeaderAppearance::iconSize(),HeaderAppearance::iconSize());
            label->setPixmap(VectorIcons::getPixmap(label==m_realtimePulseDot?IconType::GenerationBolt:IconType::Cube3D,HeaderAppearance::iconSize(),"#ffce6f"));
        }
        for(auto* label:m_row1Widget->findChildren<QLabel*>())if(!label->pixmap().isNull()) {
            label->setFixedSize(size,size);label->setPixmap(QPixmap(":/icons/icon.png").scaled(size,size,Qt::KeepAspectRatio,Qt::SmoothTransformation));
        }
        updateGeometry();updateTitleFont();updateStatusPillVisibility();
    });

    m_savedRefresh.setInterval(30000);
    connect(&m_savedRefresh, &QTimer::timeout, this, &AppHeader::updateSavedLabel);
    m_savedRefresh.start();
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
                    "color:#38bdf8; font-size:16px; font-weight:700;\">2</span>")
                .arg(App::Application::getTitleFontFamily()).replace("#00d2ff",Theme::primary().name()).replace("#38bdf8",Theme::icon(QColor("#38bdf8")).name()));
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
