#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QHash>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <vector>
#include <QString>
#include <functional>

namespace UI {

struct ProjectTab {
    QString id;
    QString name;
    bool isModified{false};
};

class TabsBar : public QWidget {
    Q_OBJECT

public:
    explicit TabsBar(QWidget* parent = nullptr);
    ~TabsBar() override = default;

    void setTabs(const std::vector<ProjectTab>& tabs, const QString& activeTabId);
    void addTab(const QString& id, const QString& name);
    void removeTab(const QString& id);
    void renameTab(const QString& id, const QString& newName);
    void setActiveTab(const QString& id);
    QString getActiveTabId() const { return m_activeTabId; }
    const std::vector<ProjectTab>& tabs() const { return m_tabs; }

signals:
    void tabSwitched(const QString& tabId);
    void tabAddRequested();
    void tabCloseRequested(const QString& tabId);
    void tabRenamed(const QString& tabId, const QString& newName);
    void tabsReordered();

private:
    void updateDragTarget(const QString& id, int globalX);
    void commitDrag();
    static void slideTo(QWidget* tab, const QPoint& to, int ms);
    QHash<QWidget*, QRect> m_dragSlots;
    QWidget* m_dropLine{nullptr};
    QString m_dragId;
    int m_dragTarget{-1};
    void rebuildTabButtons();
    void updateTabGeometry();
    void startRenaming(const QString& tabId, QWidget* tabWidget, QLabel* label);

    std::vector<ProjectTab> m_tabs;
    QString m_activeTabId;

    QHBoxLayout* m_mainLayout{nullptr};
    QWidget* m_tabsContainer{nullptr};
    QHBoxLayout* m_tabsLayout{nullptr};
    QPushButton* m_addTabBtn{nullptr};
};

} // namespace UI
