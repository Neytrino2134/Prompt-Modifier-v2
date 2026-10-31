#include "UiDesign.h"
#include "services/NotificationEvents.h"
#include "AppHeader.h"
#include "VectorIcons.h"
#include "Localization.h"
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

void AppHeader::setFps(int fps) {
    if (m_fpsDisplayLabel) {
        m_fpsDisplayLabel->setText(QString("%1 FPS").arg(fps));
    }
}

void AppHeader::setSystemStatus(const QString &status, bool isProcessing) {
    if (!m_systemStatusLabel)
        return;
    m_systemStatusLabel->setText("System: " + status);
    m_systemStatusLabel->setStyleSheet(Design::badge(isProcessing?"#38bdf8":"#00dbc4"));
}

void AppHeader::setCanvasMessage(const QString &message) {
    if (!m_canvasMessageLabel)
        return;
    // Fixed-width pill: long messages are cut short, the tooltip keeps the full text.
    const int available = m_canvasMessageLabel->width() - 28;
    m_canvasMessageLabel->setText(m_canvasMessageLabel->fontMetrics().elidedText(I18n::text(message), Qt::ElideRight, available));
    m_canvasMessageLabel->setToolTip(message);
}

void AppHeader::setCanvasInfo(const QString &text, const QString &toolTip) {
    if (!m_canvasInfoLabel)
        return;
    if (m_canvasInfoLabel->minimumWidth() == 0) {  // wide enough for the largest values, so the pill never resizes
        const QString widest = I18n::text("Entities") + ": 9999 (999) • " + I18n::text("Zoom") + ": 1000%";
        m_canvasInfoLabel->setMinimumWidth(m_canvasInfoLabel->fontMetrics().horizontalAdvance(widest) + 28);
    }
    m_canvasInfoLabel->setText(text);
    m_canvasInfoLabel->setToolTip(toolTip);
}

void AppHeader::setAutoSaveCountdown(int seconds) {
    if (!m_autoSaveLabel)
        return;
    m_autoSaveLabel->setText(seconds<=0?"Saved":QString("Auto-save: %1s").arg(seconds));
    m_autoSaveLabel->setStyleSheet(Design::badge(seconds<=0?"#00dbc4":"#a6bdd7"));
}

void AppHeader::setTaskQueueStats(int running, int queued, int completed, int failed,
                                  const QString &activeSnippet) {
    if (m_realtimeCountsLabel) {
        if (running == 0 && queued == 0 && completed == 0 && failed == 0) {
            m_realtimeCountsLabel->setText("Queue idle");
        } else {
            m_realtimeCountsLabel->setText(QString("%1 running | %2 queued | %3 done | %4 failed")
                                               .arg(running)
                                               .arg(queued)
                                               .arg(completed)
                                               .arg(failed));
        }
    }
    if (m_activeSnippetLabel) {
        m_activeSnippetLabel->setText(activeSnippet);
    }
}

void AppHeader::setBatchStats(int activeJobs, int totalItems, int readyDownloads) {
    if (m_batchCountsLabel) {
        if (activeJobs == 0 && readyDownloads == 0) {
            m_batchCountsLabel->setText("No active batches");
        } else {
            m_batchCountsLabel->setText(QString("%1 jobs (%2 frames) | %3 ready to download")
                                            .arg(activeJobs)
                                            .arg(totalItems)
                                            .arg(readyDownloads));
        }
    }
}

void AppHeader::startExecutionTimer() {
    m_executionTimer.restart();
    m_isTimerRunning = true;
    m_timerRefresh.start();
    updateTimerDisplay();
}

void AppHeader::stopExecutionTimer() {
    m_isTimerRunning = false;
    m_timerRefresh.stop();
    updateTimerDisplay();
}

void AppHeader::resetExecutionTimer() {
    m_isTimerRunning = false;
    m_timerRefresh.stop();
    if (m_timerDisplayLabel) {
        m_timerDisplayLabel->setText("0.00s");
    }
}

void AppHeader::updateTimerDisplay() {
    if (!m_timerDisplayLabel)
        return;
    qint64 ms = m_isTimerRunning ? m_executionTimer.elapsed() : 0;
    double sec = ms / 1000.0;
    m_timerDisplayLabel->setText(QString("%1s").arg(sec, 0, 'f', 2));
}

void AppHeader::showToast(const QString &message, const QString &type) {
    showToast(message,type,false);
}
void AppHeader::showToast(const QString &message, const QString &type,bool important) {
    Services::Notifications::post(message, type,{},important);
}

void AppHeader::onToastTimeout() {
    if (m_toastNotificationLabel) {
        m_toastNotificationLabel->setVisible(false);
    }
}

} // namespace UI
