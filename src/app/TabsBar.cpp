#include "TabsBar.h"
#include <QMouseEvent>
#include <QInputDialog>

namespace UI {

class TabItemWidget : public QWidget {
    Q_OBJECT
public:
    TabItemWidget(const QString& id, const QString& name, bool isActive, bool canClose, QWidget* parent = nullptr)
        : QWidget(parent), m_id(id), m_name(name), m_isActive(isActive), m_canClose(canClose)
    {
        setFixedHeight(26);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_StyledBackground, true);

        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(8, 0, 4, 0);
        layout->setSpacing(6);

        // Dot indicator
        m_dot = new QLabel(this);
        m_dot->setFixedSize(6, 6);
        layout->addWidget(m_dot);

        // Label
        m_nameLabel = new QLabel(m_name, this);
        layout->addWidget(m_nameLabel);

        // Close button
        if (m_canClose) {
            m_closeBtn = new QPushButton("×", this);
            m_closeBtn->setFixedSize(16, 16);
            m_closeBtn->setCursor(Qt::PointingHandCursor);
            m_closeBtn->setStyleSheet(
                "QPushButton { background: transparent; color: rgba(156, 163, 175, 0.6); border: none; border-radius: 3px; font-size: 13px; font-weight: bold; line-height: 14px; padding: 0; }"
                "QPushButton:hover { background: rgba(239, 68, 68, 0.3); color: #f87171; }"
            );
            connect(m_closeBtn, &QPushButton::clicked, this, [this]() {
                emit closeClicked(m_id);
            });
            layout->addWidget(m_closeBtn);
        }

        updateStyles();
    }

    QString getId() const { return m_id; }
    QString getName() const { return m_name; }

    void setName(const QString& name) {
        m_name = name;
        if (m_nameLabel) {
            m_nameLabel->setText(m_name);
        }
    }

    void setActive(bool active) {
        if (m_isActive == active) return;
        m_isActive = active;
        updateStyles();
    }

    void setCanClose(bool canClose) {
        if (m_canClose == canClose) return;
        m_canClose = canClose;
        if (m_closeBtn) {
            m_closeBtn->setVisible(m_canClose);
        }
    }

signals:
    void tabClicked(const QString& id);
    void closeClicked(const QString& id);
    void renameRequested(const QString& id);

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            event->accept();
            emit tabClicked(m_id);
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            event->accept();
            emit renameRequested(m_id);
            return;
        }
        QWidget::mouseDoubleClickEvent(event);
    }

private:
    void updateStyles() {
        if (m_dot) {
            m_dot->setStyleSheet(QString(
                "background: %1; border-radius: 3px;"
            ).arg(m_isActive ? "#ffffff" : "rgba(156, 163, 175, 0.4)"));
        }
        if (m_nameLabel) {
            m_nameLabel->setStyleSheet(QString(
                "color: %1; font-size: 11px; font-weight: %2; background: transparent;"
            ).arg(m_isActive ? "#ffffff" : "#9ca3af", m_isActive ? "600" : "500"));
        }
        if (m_isActive) {
            setStyleSheet(
                "UI--TabItemWidget {"
                "  background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284c7, stop:1 #0ea5e9);"
                "  border: 1px solid #38bdf8;"
                "  border-radius: 5px;"
                "}"
            );
        } else {
            setStyleSheet(
                "UI--TabItemWidget {"
                "  background: rgba(31, 41, 55, 0.7);"
                "  border: 1px solid rgba(75, 85, 99, 0.4);"
                "  border-radius: 5px;"
                "}"
                "UI--TabItemWidget:hover {"
                "  background: rgba(55, 65, 81, 0.85);"
                "  border-color: rgba(107, 114, 128, 0.7);"
                "}"
            );
        }
    }

    QString m_id;
    QString m_name;
    bool m_isActive{false};
    bool m_canClose{false};
    QLabel* m_dot{nullptr};
    QLabel* m_nameLabel{nullptr};
    QPushButton* m_closeBtn{nullptr};
};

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
    for (int i = 0; i < m_tabsLayout->count(); ++i) {
        auto* item = m_tabsLayout->itemAt(i);
        if (item && item->widget()) {
            auto* tabWidget = qobject_cast<TabItemWidget*>(item->widget());
            if (tabWidget && tabWidget->getId() == id) {
                tabWidget->setName(newName);
            }
        }
    }
}

void TabsBar::setActiveTab(const QString& id) {
    if (m_activeTabId == id) return;
    m_activeTabId = id;
    for (int i = 0; i < m_tabsLayout->count(); ++i) {
        auto* item = m_tabsLayout->itemAt(i);
        if (item && item->widget()) {
            auto* tabWidget = qobject_cast<TabItemWidget*>(item->widget());
            if (tabWidget) {
                tabWidget->setActive(tabWidget->getId() == id);
            }
        }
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
        auto* tabWidget = new TabItemWidget(tab.id, tab.name, isActive, m_tabs.size() > 1, m_tabsContainer);

        connect(tabWidget, &TabItemWidget::tabClicked, this, [this](const QString& tid) {
            if (m_activeTabId != tid) {
                setActiveTab(tid);
                emit tabSwitched(tid);
            }
        });

        connect(tabWidget, &TabItemWidget::closeClicked, this, [this](const QString& tid) {
            emit tabCloseRequested(tid);
        });

        connect(tabWidget, &TabItemWidget::renameRequested, this, [this](const QString& tid) {
            QString curName;
            for (const auto& t : m_tabs) {
                if (t.id == tid) { curName = t.name; break; }
            }
            bool ok = false;
            QString newName = QInputDialog::getText(this, "Rename Tab", "Tab Name:", QLineEdit::Normal, curName, &ok);
            if (ok && !newName.trimmed().isEmpty()) {
                renameTab(tid, newName.trimmed());
                emit tabRenamed(tid, newName.trimmed());
            }
        });

        m_tabsLayout->addWidget(tabWidget);
    }
}

} // namespace UI

#include "TabsBar.moc"
