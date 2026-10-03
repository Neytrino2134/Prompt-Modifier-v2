#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QCheckBox>
#include <QScrollArea>
#include <vector>
#include "../services/LogService.h"

namespace UI {

class DebugConsolePanel : public QWidget {
    Q_OBJECT

public:
    explicit DebugConsolePanel(QWidget* parent = nullptr);
    ~DebugConsolePanel() override = default;

    void toggleVisible();
    void setExpanded(bool expanded);
    bool isExpanded() const { return m_isExpanded; }

    void refreshLogs();

signals:
    void visibilityChanged(bool visible);
    void expandedChanged(bool expanded);

protected:
    void paintEvent(QPaintEvent* event) override;

private slots:
    void onLogAdded(const Services::LogEntry& entry);
    void onLogsCleared();
    void onFilterChanged(int filterIndex);
    void onSearchChanged(const QString& query);
    void onCopyAll();
    void onClear();
    void onToggleExpand();

private:
    void setupUI();
    void updateFilterCounts();
    QWidget* createLogRowWidget(const Services::LogEntry& entry);

    bool m_isExpanded{false};
    int m_activeFilter{0}; // 0: All, 1: Success, 2: Info, 3: Warning, 4: Error
    QString m_searchQuery;
    bool m_autoScroll{true};

    // UI elements
    QLabel* m_titleLabel{nullptr};
    QLabel* m_eventsCountBadge{nullptr};
    QPushButton* m_copyAllBtn{nullptr};
    QPushButton* m_clearBtn{nullptr};
    QPushButton* m_expandBtn{nullptr};
    QPushButton* m_closeBtn{nullptr};

    QPushButton* m_filterAllBtn{nullptr};
    QPushButton* m_filterSuccessBtn{nullptr};
    QPushButton* m_filterInfoBtn{nullptr};
    QPushButton* m_filterWarningBtn{nullptr};
    QPushButton* m_filterErrorBtn{nullptr};

    QLineEdit* m_searchInput{nullptr};
    QCheckBox* m_autoScrollChk{nullptr};

    QScrollArea* m_scrollArea{nullptr};
    QWidget* m_logListContainer{nullptr};
    QVBoxLayout* m_logListLayout{nullptr};
};

} // namespace UI
