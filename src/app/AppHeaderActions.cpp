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
    if (watched == m_row1Widget) {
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
    if (m_isBatchMode) {
        m_modePillBtn->setText("📦 Batch API (-50%)   [Queued]");
        m_modePillBtn->setStyleSheet(
            "QPushButton { background: #1e1b4b; color: #a5b4fc; border: 1px solid #6366f1; border-radius: "
            "8px; padding: 0 12px; font-size: 11px; font-weight: bold; }"
            "QPushButton:hover { background: #2e2870; border-color: #818cf8; color: #ffffff; }");
    } else {
        m_modePillBtn->setText("⚡ Realtime Direct   [Direct]");
        m_modePillBtn->setStyleSheet(
            "QPushButton { background: #141d2b; color: #cbd5e1; border: 1px solid #28374d; border-radius: "
            "8px; padding: 0 12px; font-size: 11px; font-weight: 600; }"
            "QPushButton:hover { background: #1e2a3c; border-color: #38bdf8; color: #ffffff; }");
    }
    emit batchModeToggled(m_isBatchMode);
}

void AppHeader::onPinClicked() {
    m_isAlwaysOnTop = !m_isAlwaysOnTop;
    if (m_isAlwaysOnTop) {
        m_pinBtn->setStyleSheet(
            "background: #0c4a6e; color: #38bdf8; border: 1px solid #0284c7; border-radius: 6px;");
        showToast("Window Pinned Always on Top", "info");
    } else {
        m_pinBtn->setStyleSheet("");
        showToast("Window Unpinned", "info");
    }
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
