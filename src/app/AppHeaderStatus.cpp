#include "UiDesign.h"
#include "services/NotificationEvents.h"
#include "AppHeader.h"
#include "VectorIcons.h"
#include "Localization.h"
#include "Application.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QMenu>
#include <QSettings>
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
    updateStatusPillVisibility();
}

void AppHeader::markSaved() {
    m_lastSaved = QDateTime::currentDateTime();
    updateSavedLabel();
}

void AppHeader::setRealtimeSave(bool on) {
    if (!m_autoSaveLabel || m_realtimeSave == on)
        return;
    m_realtimeSave = on;
    if (!m_realtimePulse) {
        // Overlay over the pill: a floppy-disk icon on the left and, now and then, a white glint sweeping across.
        class Overlay final : public QWidget {
        public:
            using QWidget::QWidget;
            double progress = -1;
        protected:
            void paintEvent(QPaintEvent *) override {
                QPainter p(this);
                p.setRenderHint(QPainter::Antialiasing);
                p.drawPixmap(10, (height() - 16) / 2, VectorIcons::getPixmap(IconType::Save, 16, "#00dbc4"));
                if (progress < 0 || progress > 1)
                    return;
                QPainterPath clip;
                clip.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
                p.setClipPath(clip);
                const double band = 46, x = -band + progress * (width() + band * 2);
                QLinearGradient glint(x, 0, x + band, height() * 0.6);
                glint.setColorAt(0, QColor(255, 255, 255, 0));
                glint.setColorAt(0.5, QColor(255, 255, 255, 120));
                glint.setColorAt(1, QColor(255, 255, 255, 0));
                p.fillRect(rect(), glint);
            }
        };
        auto *overlay = new Overlay(m_autoSaveLabel);
        overlay->setObjectName("realtimeShimmer");
        overlay->setAttribute(Qt::WA_TransparentForMouseEvents);
        // The pill's selector-less badge stylesheet cascades to children and would paint an opaque fill over the text.
        overlay->setAttribute(Qt::WA_NoSystemBackground);
        overlay->setStyleSheet("background:transparent;border:0;padding:0;");
        overlay->setGeometry(m_autoSaveLabel->rect());
        overlay->hide();
        m_autoSaveLabel->installEventFilter(this);
        m_realtimePulse = new QTimer(this);
        m_realtimePulse->setInterval(33);
        connect(m_realtimePulse, &QTimer::timeout, this, [this, overlay] {
            // One sweep (~0.9 s) every ~7 s; the timer only repaints while a sweep is running.
            m_pulseStep = (m_pulseStep + 1) % 210;
            const bool sweeping = m_pulseStep < 27;
            if (sweeping || overlay->progress >= 0) {
                overlay->progress = sweeping ? m_pulseStep / 26.0 : -1;
                overlay->update();
            }
        });
    }
    auto *overlay = m_autoSaveLabel->findChild<QWidget *>("realtimeShimmer");
    if (on) {
        m_autoSaveLabel->setText(QString::fromUtf8("     Realtime"));
        m_autoSaveLabel->setToolTip(I18n::text("Realtime autosave: the project is saved after every change"));
        overlay->setGeometry(m_autoSaveLabel->rect());
        overlay->show();
        overlay->raise();
        m_realtimePulse->start();
    } else {
        m_realtimePulse->stop();
        overlay->hide();
        updateSavedLabel();
    }
}

void AppHeader::updateSavedLabel() {
    if (!m_autoSaveLabel)
        return;
    if (m_realtimeSave) {
        if (m_lastSaved.isValid())
            m_autoSaveLabel->setToolTip(I18n::text("Realtime autosave: last saved ") + m_lastSaved.toString("HH:mm:ss"));
        return;
    }
    if (!m_lastSaved.isValid()) {
        m_autoSaveLabel->setText(I18n::text("Not saved yet"));
        return;
    }
    const qint64 minutes = m_lastSaved.secsTo(QDateTime::currentDateTime()) / 60;
    m_autoSaveLabel->setText(minutes < 1    ? I18n::text("Saved: just now")
                             : minutes < 60 ? I18n::text("Saved: %1 min ago").arg(minutes)
                                            : I18n::text("Saved: %1 h ago").arg(minutes / 60));
    m_autoSaveLabel->setToolTip(m_lastSaved.toString("dd.MM.yyyy HH:mm:ss"));
}

void AppHeader::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateStatusPillVisibility();
}

void AppHeader::applyStatusToggle() {
    if (!m_statusToggleBtn)
        return;
    m_statusToggleBtn->setIcon(VectorIcons::get(m_statusHidden ? IconType::EyeOff : IconType::Eye, 24, "#94a3b8", "#e2e8f0", "#e2e8f0"));
    m_statusToggleBtn->setToolTip(I18n::text(m_statusHidden ? "Show Status" : "Hide Status"));
    updateStatusPillVisibility();
}

void AppHeader::updateStatusPillVisibility() {
    // The eye hides the whole status area: the save / entity / zoom pills of the status row too.
    for (QWidget *pill : {static_cast<QWidget *>(m_canvasInfoLabel), static_cast<QWidget *>(m_autoSaveLabel)})
        if (pill && pill->isVisibleTo(m_row2Widget) == m_statusHidden)
            pill->setVisible(!m_statusHidden);
    if (m_statusHidden) {
        for (QWidget *pill : {static_cast<QWidget *>(m_canvasMessageLabel), static_cast<QWidget *>(m_systemStatusLabel),
                              static_cast<QWidget *>(m_timerDisplayLabel), static_cast<QWidget *>(m_fpsDisplayLabel)})
            if (pill && pill->isVisibleTo(m_row3Widget))
                pill->setVisible(false);
        return;
    }
    if (!m_row3Widget || !m_redoBtn || !m_debugConsoleBtn)
        return;
    const int left = m_redoBtn->geometry().right();
    if (left <= 0)
        return;  // not laid out yet
    const int spacing = m_row3Widget->layout() ? m_row3Widget->layout()->spacing() : 8;
    constexpr int tabsMinimum = 260, margins = 24, afterUndo = 10;
    int available = m_row3Widget->width() - left - afterUndo - tabsMinimum - margins - m_debugConsoleBtn->width() - (m_statusToggleBtn ? m_statusToggleBtn->width() + spacing : 0) - spacing * 2;
    // Most important first: FPS stays longest, the canvas message goes first.
    QWidget *const order[] = {m_fpsDisplayLabel, m_timerDisplayLabel, m_systemStatusLabel, m_canvasMessageLabel};
    for (QWidget *pill : order) {
        if (!pill)
            continue;
        const int need = pill->sizeHint().width() + spacing;
        const bool show = need <= available;
        available = show ? available - need : -1;  // once one does not fit, the rest go too
        if (pill->isVisibleTo(m_row3Widget) != show)
            pill->setVisible(show);
    }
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
