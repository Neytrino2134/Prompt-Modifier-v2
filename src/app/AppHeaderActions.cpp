#include "UiDesign.h"
#include "AppHeader.h"
#include "VectorIcons.h"
#include "Application.h"
#include <QMenu>
#include <QMenuBar>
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

void AppHeader::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        if (window()) {
            if (window()->isMaximized() || window()->isFullScreen()) {
                QWidget::mousePressEvent(event);
                return;
            }
            QPoint winLocal = window()->mapFromGlobal(event->globalPosition().toPoint());
            const int border = 10;
            if (winLocal.y() <= border || winLocal.x() <= border ||
                winLocal.x() >= window()->width() - border) {
                QWidget::mousePressEvent(event);
                return;
            }
        }
#ifdef _WIN32
        ReleaseCapture();
        SendMessage(reinterpret_cast<HWND>(window()->winId()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
        event->accept();
        return;
#else
        if (window() && window()->windowHandle()) {
            window()->windowHandle()->startSystemMove();
            event->accept();
            return;
        }
#endif
    }
    QWidget::mousePressEvent(event);
}

void AppHeader::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        if (window()->isMaximized()) {
            window()->showNormal();
        } else {
            window()->showMaximized();
        }
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

bool AppHeader::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_autoSaveLabel && m_autoSaveLabel && event->type() == QEvent::Resize)
        if (auto *overlay = m_autoSaveLabel->findChild<QWidget *>("realtimeShimmer"))
            overlay->setGeometry(m_autoSaveLabel->rect());
    auto* menuBar=qobject_cast<QMenuBar*>(watched);
    if(menuBar && (event->type()==QEvent::MouseButtonPress || event->type()==QEvent::MouseButtonDblClick)) {
        auto* mouse=static_cast<QMouseEvent*>(event);
        if(menuBar->actionAt(mouse->position().toPoint()))return false;
    }
    if (menuBar || watched == m_row1Widget || watched == m_row2Widget || watched == m_row3Widget) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                if (window()) {
                    if (window()->isMaximized() || window()->isFullScreen()) {
                        return false;
                    }
                    QPoint winLocal = window()->mapFromGlobal(me->globalPosition().toPoint());
                    const int border = 10;
                    if (winLocal.y() <= border || winLocal.x() <= border ||
                        winLocal.x() >= window()->width() - border) {
                        return false;
                    }
                }
#ifdef _WIN32
                ReleaseCapture();
                SendMessage(reinterpret_cast<HWND>(window()->winId()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
                return true;
#else
                if (window() && window()->windowHandle()) {
                    window()->windowHandle()->startSystemMove();
                    return true;
                }
#endif
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                if (window()->isMaximized())
                    window()->showNormal();
                else
                    window()->showMaximized();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void AppHeader::onModePillClicked() {
    m_isBatchMode = !m_isBatchMode;
    m_modePillBtn->setText(m_isBatchMode ? "Deferred · Batch" : "Normal · Direct");
    m_modePillBtn->setIcon(VectorIcons::get(m_isBatchMode?IconType::Cube3D:IconType::GenerationBolt,24,"#ffce6f","#ffce6f","#ffce6f"));
    m_modePillBtn->setStyleSheet(Design::buttons()+"QPushButton {padding:0 12px;}");
    emit batchModeToggled(m_isBatchMode);
}

void AppHeader::setAlwaysOnTopState(bool pinned) {
    m_isAlwaysOnTop=pinned;m_pinBtn->setChecked(pinned);
}

void AppHeader::onPinClicked() {
    m_isAlwaysOnTop = !m_isAlwaysOnTop;
    m_pinBtn->setChecked(m_isAlwaysOnTop);
    showToast(m_isAlwaysOnTop?"Window Pinned Always on Top":"Window Unpinned","info");
    emit alwaysOnTopToggled(m_isAlwaysOnTop);
}

void AppHeader::onStatusLineToggleClicked() {
    m_isStatusLineOpen = !m_isStatusLineOpen;
    m_row2Widget->setVisible(m_isStatusLineOpen);
    if (m_statusLineToggleBtn) {
        m_statusLineToggleBtn->setChecked(m_isStatusLineOpen);
    }
    m_row2Widget->adjustSize();
    adjustSize();
    emit statusLineToggleRequested(m_isStatusLineOpen);
}

void AppHeader::onMainMenuToggleClicked() {
    m_isMainMenuOpen = !m_isMainMenuOpen;
    if (m_mainMenuToggleBtn) {
        m_mainMenuToggleBtn->setChecked(m_isMainMenuOpen);
    }
    emit mainMenuToggleRequested(m_isMainMenuOpen);
}

} // namespace UI
