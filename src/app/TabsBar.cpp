#include "HeaderAppearance.h"
#include <QTimer>
#include "UiDesign.h"
#include "TabsBar.h"
#include <QMouseEvent>
#include "TextEntryDialog.h"
#include <QScrollArea>
#include <QScrollBar>
#include <algorithm>

namespace UI {

class TabItemWidget : public QWidget {
    Q_OBJECT
public:
    TabItemWidget(const QString& id, const QString& name, bool isActive, bool canClose, QWidget* parent = nullptr)
        : QWidget(parent), m_id(id), m_name(name), m_isActive(isActive), m_canClose(canClose)
    {
        setObjectName("TabItemWidget");
        setFixedHeight(24);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_StyledBackground, true);

        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(6, 0, 4, 0);
        layout->setSpacing(3);

        // Dot indicator
        m_dot = new QLabel(this);
        m_dot->setFixedSize(6, 6);
        layout->addWidget(m_dot);

        // Label
        m_nameLabel = new QLabel(m_name, this);
        m_nameLabel->setProperty("i18nKeepText",true);
        m_nameLabel->setToolTip(m_name + "\nDouble-click to rename");
        layout->addWidget(m_nameLabel);

        // Close button
        m_closeBtn = new QPushButton(this);
        m_closeBtn->setObjectName("canvasTabCloseButton");
        Design::iconButton(m_closeBtn,IconType::WinClose,18);
        m_closeBtn->setEnabled(m_canClose);
        m_closeBtn->setToolTip(m_canClose?"Close Canvas Tab (Shift: without confirmation)":"The last canvas tab stays open");
        connect(m_closeBtn,&QPushButton::clicked,this,[this]{if(m_canClose)emit closeClicked(m_id);});
        layout->addWidget(m_closeBtn);

        updateStyles();
        new HeaderAppearance::Observer(this,[this] {
            setFixedHeight(24);
            if(m_closeBtn)Design::iconButton(m_closeBtn,IconType::WinClose,18);
            updateStyles();
            updateGeometry();
        });
    }

    QString getId() const { return m_id; }
    QString getName() const { return m_name; }

    void setName(const QString& name) {
        m_name = name;
        if (m_nameLabel) {
            m_nameLabel->setText(m_name);
            m_nameLabel->setToolTip(m_name + "\nDouble-click to rename");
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
            m_closeBtn->setEnabled(m_canClose);
            updateStyles();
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
            ).arg(m_isActive ? "#38bdf8" : "#64748b"));
        }
        if (m_nameLabel) {
            m_nameLabel->setStyleSheet(QString(
                "color: %1; font-size: %3px; font-weight: %2; background: transparent;"
            ).arg(m_isActive ? "#ffffff" : "#cbd5e1", m_isActive ? "700" : "500").arg(11));
        }
        if(m_closeBtn) {
            m_closeBtn->setIconSize(QSize(9,9));
            m_closeBtn->setStyleSheet(Design::buttons()+QString("QPushButton {padding:0;border-radius:4px;background:%1;} QPushButton:hover {background:#dc2626;} QPushButton:disabled {background:%1;}").arg(m_isActive?"#007dbd":"#142438"));
        }
        if (m_isActive) {
            setStyleSheet(
                "QWidget#TabItemWidget {"
                "  background: #007dbd;"
                "  border: 1px solid transparent;"
                "  border-radius: 8px;"
                "}"
            );
        } else {
            setStyleSheet(
                "QWidget#TabItemWidget {"
                "  background: #142438;"
                "  border: 1px solid transparent;"
                "  border-radius: 8px;"
                "}"
                "QWidget#TabItemWidget:hover {"
                "  background: #163e60;"
                "  border: 1px solid transparent;"
                "}"
            );
        }
        setStyleSheet(styleSheet()+QString(" QWidget#TabItemWidget {border-radius:%1px;}").arg(HeaderAppearance::radius()));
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
    setFixedHeight(44);
    setProperty("tooltipPlacement", "Bottom");
    
    m_mainLayout = new QHBoxLayout(this);
    m_mainLayout->setContentsMargins(0, 0, 0, 0);
    m_mainLayout->setSpacing(2);

    m_tabsContainer = new QWidget(this);
    m_tabsLayout = new QHBoxLayout(m_tabsContainer);
    m_tabsLayout->setContentsMargins(0, 0, 0, 0);
    m_tabsLayout->setSpacing(2);
    m_tabsLayout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_tabsLayout->setSizeConstraint(QLayout::SetNoConstraint);
    m_tabsContainer->setFixedHeight(44);

    auto* scroll=new QScrollArea(this);scroll->setObjectName("canvasTabsScroll");
    scroll->setFrameShape(QFrame::NoFrame);scroll->setStyleSheet("QScrollArea {background:transparent;border:0;}");
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);scroll->setWidget(m_tabsContainer);
    scroll->setMinimumWidth(80);scroll->setFixedHeight(44);
    m_mainLayout->addWidget(scroll,1);

    m_addTabBtn = new QPushButton("+", this);
    m_addTabBtn->setFixedSize(40, 40);
    m_addTabBtn->setToolTip("New Canvas Tab (Ctrl+T)");
    m_addTabBtn->setCursor(Qt::PointingHandCursor);
    m_addTabBtn->setStyleSheet(
        "QPushButton { background: #1a2536; color: #94a3b8; border: 1px solid transparent; border-radius: 8px; font-weight: bold; font-size: 14px; padding: 0; }"
        "QPushButton:hover { background: #0284c7; color: #ffffff; border-color: transparent; }"
    );
    Design::iconButton(m_addTabBtn,IconType::Plus);
    connect(m_addTabBtn, &QPushButton::clicked, this, &TabsBar::tabAddRequested);
    m_mainLayout->addWidget(m_addTabBtn);

    m_mainLayout->setSizeConstraint(QLayout::SetNoConstraint);
    setMinimumWidth(124);
    new HeaderAppearance::Observer(this,[this,scroll] {
        const int height=28;
        setFixedHeight(height);m_tabsContainer->setFixedHeight(height);scroll->setFixedHeight(height);
        Design::iconButton(m_addTabBtn,IconType::Plus,24);updateTabGeometry();
        QTimer::singleShot(0,this,[this]{updateTabGeometry();});
    });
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
    updateTabGeometry();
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
                if(tabWidget->getId()==id)if(auto* scroll=findChild<QScrollArea*>("canvasTabsScroll"))scroll->ensureWidgetVisible(tabWidget,0,0);
            }
        }
    }
}

void TabsBar::rebuildTabButtons() {
    // Clear existing widgets
    QLayoutItem* item;
    while ((item = m_tabsLayout->takeAt(0)) != nullptr) {
        if(auto* widget=item->widget()) {
            widget->hide();widget->setEnabled(false);
            disconnect(widget,nullptr,this,nullptr);
            widget->deleteLater();
        }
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
            TextEntryDialog dialog("Переименовать вкладку", "Название вкладки", curName, this);
            dialog.setObjectName("RenameTabDialog");
            const bool ok = dialog.exec()==QDialog::Accepted;
            const QString newName = dialog.text();
            if (ok && !newName.isEmpty()) {
                renameTab(tid, newName.trimmed());
                emit tabRenamed(tid, newName.trimmed());
            }
        });

        m_tabsLayout->addWidget(tabWidget);
        // Children created after the scroll container is shown need an explicit show.
        tabWidget->show();
    }
    updateTabGeometry();
}

void TabsBar::updateTabGeometry() {
    m_tabsLayout->invalidate();
    const int contentWidth = m_tabsLayout->sizeHint().width();
    m_tabsContainer->resize(contentWidth,28);
    m_tabsLayout->activate();
    auto* scroll=findChild<QScrollArea*>("canvasTabsScroll");
    setMaximumWidth(std::max(124, contentWidth + 26));
    for(auto* tab:m_tabsContainer->findChildren<TabItemWidget*>())if(tab->getId()==m_activeTabId)scroll->ensureWidgetVisible(tab,0,0);
}

} // namespace UI

#include "TabsBar.moc"
