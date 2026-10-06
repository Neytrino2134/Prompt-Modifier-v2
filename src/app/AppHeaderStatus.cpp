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

void AppHeader::setFps(int fps) {
    if (m_fpsDisplayLabel) {
        m_fpsDisplayLabel->setText(QString("%1 FPS").arg(fps));
    }
}

void AppHeader::setSystemStatus(const QString &status, bool isProcessing) {
    if (!m_systemStatusLabel)
        return;
    if (isProcessing) {
        m_systemStatusLabel->setText("System: " + status);
        m_systemStatusLabel->setStyleSheet(
            "background: #141d2b; color: #38bdf8; border: 1px solid #38bdf8; border-radius: 8px; padding: "
            "4px 10px; font-size: 11px; font-weight: bold;");
    } else {
        m_systemStatusLabel->setText("System: " + status);
        m_systemStatusLabel->setStyleSheet(
            "background: #141d2b; color: #10b981; border: 1px solid #28374d; border-radius: 8px; padding: "
            "4px 10px; font-size: 11px; font-weight: bold;");
    }
}

void AppHeader::setAutoSaveCountdown(int seconds) {
    if (!m_autoSaveLabel)
        return;
    if (seconds <= 0) {
        m_autoSaveLabel->setText("● Saved");
        m_autoSaveLabel->setStyleSheet(
            "background: #141d2b; color: #10b981; border: 1px solid #28374d; border-radius: 8px; padding: "
            "4px 10px; font-size: 11px; font-family: 'Consolas', monospace;");
    } else {
        m_autoSaveLabel->setText(QString("● Auto-save: %1s").arg(seconds));
        m_autoSaveLabel->setStyleSheet(
            "background: #141d2b; color: #94a3b8; border: 1px solid #28374d; border-radius: 8px; padding: "
            "4px 10px; font-size: 11px; font-family: 'Consolas', monospace;");
    }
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
    if (!m_toastNotificationLabel)
        return;
    m_toastNotificationLabel->setText(message);
    if (type == "error") {
        m_toastNotificationLabel->setStyleSheet(
            "background: #451a1a; color: #fca5a5; border: 1px solid #ef4444; border-radius: 6px; padding: "
            "4px 12px; font-size: 11px; font-weight: 600;");
    } else if (type == "success") {
        m_toastNotificationLabel->setStyleSheet(
            "background: #064e3b; color: #6ee7b7; border: 1px solid #10b981; border-radius: 6px; padding: "
            "4px 12px; font-size: 11px; font-weight: 600;");
    } else {
        m_toastNotificationLabel->setStyleSheet(
            "background: #0c4a6e; color: #7dd3fc; border: 1px solid #0284c7; border-radius: 6px; padding: "
            "4px 12px; font-size: 11px; font-weight: 600;");
    }
    m_toastNotificationLabel->setVisible(true);
    m_toastTimer.start(3500);
}

void AppHeader::onToastTimeout() {
    if (m_toastNotificationLabel) {
        m_toastNotificationLabel->setVisible(false);
    }
}

} // namespace UI
