#include "TabsBar.h"
#include <QMouseEvent>
#include <QInputDialog>

namespace UI {

TabsBar::TabsBar(QWidget* parent)
    : QWidget(parent) {
    setFixedHeight(34);
    
    m_mainLayout = new QHBoxLayout(this);
    m_mainLayout->setContentsMargins(0, 0, 0, 0);
    m_mainLayout->setSpacing(4);

    m_tabsContainer = new QWidget(this);
    m_tabsLayout = new QHBoxLayout(m_tabsContainer);
    m_tabsLayout->setContentsMargins(0, 0, 0, 0);
    m_tabsLayout->setSpacing(3);
    m_tabsLayout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    m_mainLayout->addWidget(m_tabsContainer);

    m_addTabBtn = new QPushButton("+", this);
    m_addTabBtn->setFixedSize(24, 24);
    m_addTabBtn->setToolTip("New Canvas Tab (Ctrl+T)");
    m_addTabBtn->setCursor(Qt::PointingHandCursor);
    m_addTabBtn->setStyleSheet(
        "QPushButton { background: rgba(31, 41, 55, 0.7); color: #9ca3af; border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px; font-weight: bold; font-size: 14px; padding: 0; }"
        "QPushButton:hover { background: #00d2ff; color: #0f172a; border-color: #00d2ff; }"
    );
    connect(m_addTabBtn, &QPushButton::clicked, this, &TabsBar::tabAddRequested);
    m_mainLayout->addWidget(m_addTabBtn);

    m_mainLayout->addStretch();
}

void TabsBar::setTabs(const std::vector<ProjectTab>& tabs, const QString& activeTabId) {
    m_tabs = tabs;
    m_activeTabId = activeTabId;
    rebuildTabButtons();
}

void TabsBar::addTab(const QString& id, const QString& name) {
    m_tabs.push_back({id, name, false});
    m_activeTabId = id;
    rebuildTabButtons();
}

void TabsBar::removeTab(const QString& id) {
    for (auto it = m_tabs.begin(); it != m_tabs.end(); ++it) {
        if (it->id == id) {
            m_tabs.erase(it);
            break;
        }
    }
    if (m_activeTabId == id) {
        m_activeTabId = m_tabs.empty() ? "" : m_tabs.back().id;
    }
    rebuildTabButtons();
}

void TabsBar::renameTab(const QString& id, const QString& newName) {
    for (auto& tab : m_tabs) {
        if (tab.id == id) {
            tab.name = newName;
            break;
        }
    }
    rebuildTabButtons();
}

void TabsBar::setActiveTab(const QString& id) {
    if (m_activeTabId != id) {
        m_activeTabId = id;
        rebuildTabButtons();
    }
}

void TabsBar::rebuildTabButtons() {
    // Clear existing widgets
    QLayoutItem* item;
    while ((item = m_tabsLayout->takeAt(0)) != nullptr) {
        delete item->widget();
        delete item;
    }

    for (const auto& tab : m_tabs) {
        bool isActive = (tab.id == m_activeTabId);
        auto* tabWidget = new QWidget(m_tabsContainer);
        tabWidget->setFixedHeight(26);
        tabWidget->setCursor(Qt::PointingHandCursor);

        auto* tabLayout = new QHBoxLayout(tabWidget);
        tabLayout->setContentsMargins(8, 0, 4, 0);
        tabLayout->setSpacing(6);

        // Dot indicator
        auto* dot = new QLabel(tabWidget);
        dot->setFixedSize(6, 6);
        dot->setStyleSheet(QString(
            "background: %1; border-radius: 3px; %2"
        ).arg(isActive ? "#ffffff" : "rgba(156, 163, 175, 0.4)",
              isActive ? "box-shadow: 0 0 4px #ffffff;" : ""));
        tabLayout->addWidget(dot);

        // Label
        auto* nameLabel = new QLabel(tab.name, tabWidget);
        nameLabel->setStyleSheet(QString(
            "color: %1; font-size: 11px; font-weight: %2; background: transparent;"
        ).arg(isActive ? "#ffffff" : "#9ca3af", isActive ? "600" : "500"));
        tabLayout->addWidget(nameLabel);

        // Close button
        if (m_tabs.size() > 1) {
            auto* closeBtn = new QPushButton("×", tabWidget);
            closeBtn->setFixedSize(16, 16);
            closeBtn->setCursor(Qt::PointingHandCursor);
            closeBtn->setStyleSheet(
                "QPushButton { background: transparent; color: rgba(156, 163, 175, 0.6); border: none; border-radius: 3px; font-size: 13px; font-weight: bold; line-height: 14px; padding: 0; }"
                "QPushButton:hover { background: rgba(239, 68, 68, 0.3); color: #f87171; }"
            );
            QString tid = tab.id;
            connect(closeBtn, &QPushButton::clicked, this, [this, tid]() {
                emit tabCloseRequested(tid);
            });
            tabLayout->addWidget(closeBtn);
        }

        if (isActive) {
            tabWidget->setStyleSheet(
                "QWidget { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284c7, stop:1 #0ea5e9); border: 1px solid #38bdf8; border-radius: 5px; }"
            );
        } else {
            tabWidget->setStyleSheet(
                "QWidget { background: rgba(31, 41, 55, 0.7); border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 5px; }"
                "QWidget:hover { background: rgba(55, 65, 81, 0.85); border-color: rgba(107, 114, 128, 0.7); }"
            );
        }

        QString tid = tab.id;
        // Switch tab on click
        tabWidget->installEventFilter(this);
        // Direct click event via lambda using event filter or custom widget
        // Simple double click to rename
        nameLabel->installEventFilter(this);
        nameLabel->setProperty("tabId", tid);
        tabWidget->setProperty("tabId", tid);

        m_tabsLayout->addWidget(tabWidget);
    }
}

} // namespace UI
