#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QTableWidget>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QProgressBar>
#include <QTimer>
#include <QTabWidget>

namespace UI {

struct TaskQueueItem {
    QString id;
    QString nodeTitle;
    QString taskType;
    QString promptSnippet;
    QString status; // "Queued", "Processing", "Completed", "Failed"
    int progressPercent{0};
    QString timestamp;
};

class TaskQueueModal : public QDialog {
    Q_OBJECT

public:
    explicit TaskQueueModal(QWidget* parent = nullptr);
    ~TaskQueueModal() override = default;

    void refreshTasks();

private slots:
    void onClearFinished();
    void onCancelSelected();

private:
    void setupUi();

    QTableWidget* m_tableWidget{nullptr};
    QTableWidget* m_batchTable{nullptr};
    QTabWidget* m_tabs{nullptr};
    QLabel* m_statusSummaryLabel{nullptr};
    QPushButton* m_clearFinishedBtn{nullptr};
    QPushButton* m_cancelBtn{nullptr};
    QPushButton* m_closeBtn{nullptr};
    QTimer m_refreshTimer;
};

} // namespace UI
