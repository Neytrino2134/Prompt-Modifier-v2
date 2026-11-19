#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QTimer>
#include <QElapsedTimer>
#include <vector>
#include <memory>

#include "TabsBar.h"

#include <QDateTime>

namespace UI {

class AppHeader : public QWidget {
    Q_OBJECT

public:
    explicit AppHeader(QWidget* parent = nullptr);
    ~AppHeader() override = default;

    TabsBar* getTabsBar() const { return m_tabsBar; }

    void setHistoryAvailability(bool canUndo, bool canRedo);
    void setFps(int fps);
    void setSystemStatus(const QString& status, bool isProcessing = false);
    // Canvas message ("Tool: Cutter", ...) and the entity / zoom summary shown in the second row.
    void setCanvasMessage(const QString& message);
    void setCanvasInfo(const QString& text, const QString& toolTip);
    void setAutoSaveCountdown(int seconds);
    // "Saved: N min ago" in the status row; call after every successful save.
    void markSaved();
    // Realtime autosave: the save pill reads "Realtime" with a pulsing dot instead of "Saved: N min ago".
    void setRealtimeSave(bool on);
    void setTaskQueueStats(int running, int queued, int completed, int failed, const QString& activeSnippet = "");
    void setBatchStats(int activeJobs, int totalItems, int readyDownloads);
    void startExecutionTimer();
    void stopExecutionTimer();
    void resetExecutionTimer();
    void showToast(const QString& message, const QString& type = "info");
    void showToast(const QString& message, const QString& type,bool important);

    void setAlwaysOnTopState(bool pinned);
    void setGenerationPanelState(bool history,bool tasks);
    bool isBatchMode() const { return m_isBatchMode; }
    bool isAlwaysOnTop() const { return m_isAlwaysOnTop; }

    void updateTitleFont();

signals:
    void languageToggleRequested();
    void helpRequested();
    void clearCacheRequested();
    void settingsRequested();
    void mediaPanelToggleRequested();
    void imageEditorRequested();
    void screenCaptureRequested();
    void clipboardHubRequested();
    void meshFlowRequested();
    void batchModeToggled(bool isBatch);
    void statusLineToggleRequested(bool isVisible);
    void mainMenuToggleRequested(bool isVisible);
    void historyRequested();
    void taskQueueRequested();
    void batchJobsRequested();
    void themeChanged(const QString& themeId);
    void panelBgChanged(const QString& bgId);
    void cursorSkinChanged(const QString& skinId);
    void fullscreenToggled();
    void cleanViewRequested();
    void reloadProjectRequested();
    void alwaysOnTopToggled(bool onTop);
    void minimizeRequested();
    void maximizeRequested();
    void windowSizeCycleRequested();
    void windowPlacementRequested(int direction);
    void closeRequested();
    void homeRequested();
    void saveRequested();
    void resetCanvasRequested();
    void clearCanvasRequested();
    void undoRequested();
    void redoRequested();
    void pollBatchRequested();
    void debugConsoleRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onModePillClicked();
    void onPinClicked();
    void onStatusLineToggleClicked();
    void onMainMenuToggleClicked();
    void updateTimerDisplay();
    void onToastTimeout();

private:
    void setupUi();
    void createRow1Titlebar();
    void createRow2StatusLine();
    void createRow3Toolbar();
    void updateSavedLabel();
    void applyStatusToggle();  // eye button: hide / show the status pills in the toolbar row
    // Status pills in the toolbar row vanish (least important first) instead of covering the tabs.
    void updateStatusPillVisibility();

    // State
    bool m_isBatchMode{false};
    bool m_isStatusLineOpen{true};
    bool m_isMainMenuOpen{false};
    bool m_isAlwaysOnTop{false};
    bool m_isToolbarCollapsed{false};
    QString m_currentLanguage{"RU"};

    // Telemetry & Timers
    QElapsedTimer m_executionTimer;
    QTimer m_timerRefresh;
    QTimer m_toastTimer;
    bool m_isTimerRunning{false};
    QDateTime m_lastSaved;
    QTimer m_savedRefresh;

    // Layouts
    QVBoxLayout* m_mainLayout{nullptr};
    QWidget* m_row1Widget{nullptr};
    QWidget* m_row2Widget{nullptr};
    QWidget* m_row3Widget{nullptr};

    // Row 1 elements
    QLabel* m_logoLabel{nullptr};
    QPushButton* m_langBtn{nullptr};
    QPushButton* m_helpBtn{nullptr};
    QPushButton* m_clearCacheBtn{nullptr};
    QPushButton* m_settingsBtn{nullptr};
    QPushButton* m_modePillBtn{nullptr};
    QLabel* m_modePillThumb{nullptr};
    QPushButton* m_notificationsBtn{nullptr};
    QPushButton* m_mainMenuToggleBtn{nullptr};
    QPushButton* m_statusLineToggleBtn{nullptr};
    QPushButton* m_historyBtn{nullptr};
    QPushButton* m_queueDrawerBtn{nullptr};
    QPushButton* m_themeBtn{nullptr};
    QPushButton* m_panelBgBtn{nullptr};
    QPushButton* m_cursorSkinBtn{nullptr};
    QPushButton* m_fullscreenBtn{nullptr};
    QPushButton* m_reloadBtn{nullptr};
    QPushButton* m_pinBtn{nullptr};
    QPushButton* m_minBtn{nullptr};
    QPushButton* m_maxBtn{nullptr};
    QPushButton* m_closeBtn{nullptr};

    // Row 2 elements
    QWidget* m_realtimeStatusBox{nullptr};
    QLabel* m_realtimePulseDot{nullptr};
    QLabel* m_realtimeCountsLabel{nullptr};
    QLabel* m_activeSnippetLabel{nullptr};
    QWidget* m_batchStatusBox{nullptr};
    QLabel* m_batchPulseDot{nullptr};
    QLabel* m_batchCountsLabel{nullptr};
    QPushButton* m_pollBatchBtn{nullptr};
    QLabel* m_autoSaveLabel{nullptr};
    bool m_realtimeSave{false};
    QTimer* m_realtimePulse{nullptr};
    int m_pulseStep{0};

    // Row 3 elements
    QPushButton* m_collapseToolbarBtn{nullptr};
    QPushButton* m_homeBtn{nullptr};
    QPushButton* m_saveBtn{nullptr};
    QPushButton* m_resetCanvasBtn{nullptr};
    QPushButton* m_clearCanvasBtn{nullptr};
    QPushButton* m_undoBtn{nullptr};
    QPushButton* m_redoBtn{nullptr};
    TabsBar* m_tabsBar{nullptr};
    QLabel* m_toastNotificationLabel{nullptr};
    QLabel* m_systemStatusLabel{nullptr};
    QLabel* m_canvasMessageLabel{nullptr};
    QLabel* m_canvasInfoLabel{nullptr};
    QLabel* m_timerDisplayLabel{nullptr};
    QLabel* m_fpsDisplayLabel{nullptr};
    QPushButton* m_debugConsoleBtn{nullptr};
    QPushButton* m_statusToggleBtn{nullptr};
    bool m_statusHidden{false};
};

} // namespace UI
