#include "HeaderAppearance.h"
#include <QTimer>
#include "UiDesign.h"
#include "TabsBar.h"
#include <QMouseEvent>
#include <QApplication>
#include <QPropertyAnimation>
#include "TextEntryDialog.h"
#include "Localization.h"
#include <QScrollArea>
#include <QScrollBar>
#include <algorithm>

namespace UI {
namespace {
// 15x15 cross with 1 px strokes, rendered at the screen's pixel ratio: the
// scaled vector glyph was too thin and blurry at tab size.
QIcon tabCloseIcon(const QColor& color) {
    // Draw in whole device pixels: at 125/150 % a logical 1 px stroke lands
    // between pixels and the cross looks uneven.
    const qreal ratio=qApp->devicePixelRatio();
    const int side=qRound(15*ratio),stroke=qMax(1,qRound(ratio)),inset=qRound(side*0.28);
    QPixmap pixmap(side,side);pixmap.fill(Qt::transparent);
    {
        QPainter painter(&pixmap);painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(color,stroke,Qt::SolidLine,Qt::FlatCap));
        const qreal center=stroke%2?0.5:0.0,a=inset+center,b=side-inset-center;
        painter.drawLine(QPointF(a,a),QPointF(b,b));painter.drawLine(QPointF(b,a),QPointF(a,b));
    }
    pixmap.setDevicePixelRatio(qreal(side)/15);
    return QIcon(pixmap);
}
void styleTabClose(QPushButton* button) {
    Design::iconButton(button,IconType::WinClose,18);
    button->setIcon(tabCloseIcon(QColor("#b8d2f0")));button->setIconSize(QSize(15,15));
    Design::whiteIconOnHover(button,tabCloseIcon(Qt::white));
}
// Long names end in "..." so a tab never grows past 20 characters.
QString tabTitle(const QString& name) {return name.size()>20?name.left(17)+"...":name;}
}

class TabItemWidget : public QWidget {
    Q_OBJECT
public:
    TabItemWidget(const QString& id, const QString& name, bool isActive, bool canClose, QWidget* parent = nullptr)
        : QWidget(parent), m_id(id), m_name(name), m_isActive(isActive), m_canClose(canClose)
    {
        setObjectName("TabItemWidget");
        setProperty("headerControl",true); // A click selects the tab instead of dragging the window.
        setFixedHeight(qMax(16,HeaderAppearance::size()-8));
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_StyledBackground, true);

        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(7, 0, 3, 0);
        layout->setSpacing(3);

        // Dot indicator
        m_dot = new QLabel(this);
        m_dot->setFixedSize(6, 6);
        layout->addWidget(m_dot);

        // Label
        m_nameLabel = new QLabel(tabTitle(m_name), this);
        m_nameLabel->setProperty("i18nKeepText",true);
        m_nameLabel->installEventFilter(this);
        m_nameLabel->setToolTip(m_name + "\nDouble-click to rename");
        layout->addWidget(m_nameLabel);

        // Close button
        m_closeBtn = new QPushButton(this);
        m_closeBtn->setObjectName("canvasTabCloseButton");
        styleTabClose(m_closeBtn);
        m_closeBtn->setEnabled(m_canClose);
        m_closeBtn->setToolTip(m_canClose?I18n::text("Close tab")+"\n"+I18n::text("Shift + click the close button to skip confirmation."):"The last canvas tab stays open");
        connect(m_closeBtn,&QPushButton::clicked,this,[this]{if(m_canClose)emit closeClicked(m_id);});
        layout->addWidget(m_closeBtn);

        updateStyles();
        new HeaderAppearance::Observer(this,[this] {
            setFixedHeight(qMax(16,HeaderAppearance::size()-8));
            if(m_closeBtn)styleTabClose(m_closeBtn);
            updateStyles();
            updateGeometry();
        });
    }

    QString getId() const { return m_id; }
    QString getName() const { return m_name; }

    void setName(const QString& name) {
        m_name = name;
        if (m_nameLabel) {
            m_nameLabel->setText(tabTitle(m_name));
            updateStyles();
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
    void widthChanged();
    void dragMoved(const QString& id, int globalX);
    void dragFinished();

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            event->accept();
            m_pressGlobal = event->globalPosition().toPoint();
            m_dragging = false;
            setPressedLook(true); // the tab sinks in while it is held
            emit tabClicked(m_id);
            return;
        }
        QWidget::mousePressEvent(event);
    }

    // Dragging a tab sideways reorders it among its neighbours (the bar swaps the widgets live).
    void mouseMoveEvent(QMouseEvent* event) override {
        if (!(event->buttons() & Qt::LeftButton)) { QWidget::mouseMoveEvent(event); return; }
        const QPoint global = event->globalPosition().toPoint();
        if (!m_dragging && (global - m_pressGlobal).manhattanLength() >= QApplication::startDragDistance()) {
            m_dragging = true;
            setCursor(Qt::ClosedHandCursor);
        }
        if (m_dragging)
            emit dragMoved(m_id, global.x());
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        setPressedLook(false);
        if (m_dragging) {
            m_dragging = false;
            setCursor(Qt::PointingHandCursor);
            emit dragFinished();
        }
        QWidget::mouseReleaseEvent(event);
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
    void setPressedLook(bool pressed) {
        if (m_pressed == pressed) return;
        m_pressed = pressed;
        if (auto* row = layout()) row->setContentsMargins(7, pressed ? 1 : 0, 3, 0);
        updateStyles();
    }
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
            m_closeBtn->setIconSize(QSize(15,15));
            m_closeBtn->setStyleSheet(Design::buttons()+QString("QPushButton {padding:0;border-radius:4px;background:%1;} QPushButton:hover {background:#0b3a66;} QPushButton:disabled {background:%1;}").arg(m_isActive?"#007dbd":"#142438"));
        }
        if (m_pressed) {
            // Pushed in: darker fill and a dark inner edge.
            setStyleSheet(QString("QWidget#TabItemWidget {background:%1;border:1px solid rgba(0,0,0,110);border-radius:8px;}")
                              .arg(m_isActive ? "#005d8c" : "#0d1a2a"));
        } else if (m_isActive) {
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
        fitWidth();
    }

    // Measure with the font the label really paints with (after every style
    // sheet in the chain, including the header's), in its bold active weight so
    // switching tabs never clips. The pill adds dot, close button, margins and a gap.
    void fitWidth() {
        if (!m_nameLabel) return;
        QFont bold = m_nameLabel->font(); bold.setWeight(QFont::Bold);
        const int labelWidth = QFontMetrics(bold).horizontalAdvance(m_nameLabel->text()) + 10;
        int pill = labelWidth;
        if (auto* row = layout()) {
            const auto margins = row->contentsMargins();
            pill += margins.left() + margins.right() + (m_dot ? m_dot->width() : 0) +
                    (m_closeBtn ? m_closeBtn->width() : 0) + row->spacing() * 2 + 6;
        }
        if (m_nameLabel->width() == labelWidth && width() == pill) return;
        m_nameLabel->setFixedWidth(labelWidth); setFixedWidth(pill);
        emit widthChanged();
    }
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == m_nameLabel && (event->type() == QEvent::FontChange || event->type() == QEvent::Polish))
            QTimer::singleShot(0, this, [this] { fitWidth(); });
        return QWidget::eventFilter(watched, event);
    }

    QPoint m_pressGlobal;
    bool m_dragging{false};
    bool m_pressed{false};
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
    m_tabsContainer->setAutoFillBackground(false); // setWidget() turns it on: a square dark block behind the tabs.
    scroll->setFixedHeight(44);
    // Rounded strip as tall as the toolbar buttons beside it.
    setObjectName("canvasTabsBar");setAttribute(Qt::WA_StyledBackground,true);
    setStyleSheet("QWidget#canvasTabsBar {background:#102034;border:1px solid transparent;border-radius:8px;}");
    m_mainLayout->setContentsMargins(6,0,6,0);
    m_mainLayout->addWidget(scroll,1);

    m_addTabBtn = new QPushButton("+", this);
    m_addTabBtn->setFixedSize(40, 40);
    m_addTabBtn->setToolTip("New Canvas Tab");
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
        const int inner=qMax(16,HeaderAppearance::size()-8);
        setFixedHeight(HeaderAppearance::size());m_tabsContainer->setFixedHeight(inner);scroll->setFixedHeight(inner);
        Design::iconButton(m_addTabBtn,IconType::Plus,inner);updateTabGeometry();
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

        connect(tabWidget, &TabItemWidget::widthChanged, this, [this] { updateTabGeometry(); });
        connect(tabWidget, &TabItemWidget::dragMoved, this, [this](const QString& tid, int globalX) { updateDragTarget(tid, globalX); });
        connect(tabWidget, &TabItemWidget::dragFinished, this, [this] { commitDrag(); });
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

// Smoothly moves a tab to `to` (replacing any slide still running on it).
void TabsBar::slideTo(QWidget* tab, const QPoint& to, int ms) {
    if (auto* running = tab->findChild<QPropertyAnimation*>("tabSlide")) { running->stop(); delete running; }
    if (tab->pos() == to) return;
    auto* slide = new QPropertyAnimation(tab, "pos", tab);
    slide->setObjectName("tabSlide");
    slide->setDuration(ms);
    slide->setEasingCurve(QEasingCurve::OutCubic);
    slide->setStartValue(tab->pos());
    slide->setEndValue(to);
    slide->start(QAbstractAnimation::DeleteWhenStopped);
}

// While a tab is held and dragged nothing is reordered yet: a bar marks the drop gap and the
// neighbours part slightly around it. The move happens on release (commitDrag).
void TabsBar::updateDragTarget(const QString& id, int globalX) {
    m_dragId = id;
    std::vector<TabItemWidget*> others;
    TabItemWidget* dragged = nullptr;
    int current = 0;
    for (int i = 0; i < m_tabsLayout->count(); ++i)
        if (auto* tab = qobject_cast<TabItemWidget*>(m_tabsLayout->itemAt(i)->widget())) {
            if (tab->getId() == id) { dragged = tab; current = int(others.size()); }
            else others.push_back(tab);
        }
    if (!dragged) return;
    // QWidgetItem::geometry() is the widget's live geometry, which the preview moves: remember the
    // untouched slots once per drag, otherwise every update would shift the tabs again.
    if (m_dragSlots.isEmpty())
        for (int i = 0; i < m_tabsLayout->count(); ++i)
            if (auto* tab = m_tabsLayout->itemAt(i)->widget()) m_dragSlots.insert(tab, tab->geometry());
    const auto slotOf = [&](QWidget* tab) { return m_dragSlots.value(tab, tab->geometry()); };
    int target = 0;
    for (auto* tab : others)
        if (m_tabsContainer->mapToGlobal(slotOf(tab).center()).x() < globalX) ++target;
    m_dragTarget = target;
    if (!m_dropLine) {
        m_dropLine = new QWidget(m_tabsContainer);
        m_dropLine->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_dropLine->setStyleSheet("background:#38bdf8;border-radius:1px;");
    }
    const bool noMove = target == current;
    const int part = noMove ? 0 : 6;
    // Only the two tabs on either side of the drop gap part; the rest stay where they are.
    for (int i = 0; i < int(others.size()); ++i) {
        const int shift = i == target - 1 ? -part : i == target ? part : 0;
        slideTo(others[i], slotOf(others[i]).topLeft() + QPoint(shift, 0), 140);
    }
    slideTo(dragged, slotOf(dragged).topLeft(), 100);
    if (noMove || others.empty()) { m_dropLine->hide(); return; }
    const auto left = slotOf(target == 0 ? others.front() : others[target - 1]);
    const int x = target == 0 ? left.left() - 3 : left.right() + 2;
    m_dropLine->setGeometry(x - 1, 3, 3, std::max(8, m_tabsContainer->height() - 6));
    m_dropLine->show();
    m_dropLine->raise();
    if (auto* scroll = findChild<QScrollArea*>("canvasTabsScroll")) scroll->ensureWidgetVisible(dragged, 0, 0);
}

void TabsBar::commitDrag() {
    if (m_dropLine) m_dropLine->hide();
    TabItemWidget* dragged = nullptr;
    std::vector<TabItemWidget*> widgets;
    for (int i = 0; i < m_tabsLayout->count(); ++i)
        if (auto* tab = qobject_cast<TabItemWidget*>(m_tabsLayout->itemAt(i)->widget())) {
            if (tab->getId() == m_dragId) dragged = tab;
            widgets.push_back(tab);
        }
    const int target = m_dragTarget;
    m_dragTarget = -1;
    // Put every tab back in its own slot before the layout is rearranged, so nothing is left offset.
    QHash<QWidget*, QPoint> offsets; // where each tab is drawn right now (slides start here)
    for (auto* tab : widgets) {
        offsets.insert(tab, tab->pos());
        if (auto* running = tab->findChild<QPropertyAnimation*>("tabSlide")) { running->stop(); delete running; }
        if (m_dragSlots.contains(tab)) tab->setGeometry(m_dragSlots.value(tab));
    }
    m_dragSlots.clear();
    if (!dragged || target < 0) return;
    std::vector<QPoint> before;
    for (auto* tab : widgets) before.push_back(offsets.value(tab, tab->pos()));
    int current = 0;
    for (int i = 0; i < int(widgets.size()); ++i) if (widgets[i] == dragged) current = i;
    if (target != current) {
        m_tabsLayout->removeWidget(dragged);
        m_tabsLayout->insertWidget(target, dragged);
        const auto from = std::find_if(m_tabs.begin(), m_tabs.end(), [&](const ProjectTab& t) { return t.id == m_dragId; });
        if (from != m_tabs.end()) {
            const ProjectTab moved = *from;
            m_tabs.erase(from);
            m_tabs.insert(m_tabs.begin() + std::min<size_t>(target, m_tabs.size()), moved);
        }
    }
    for (auto* tab : widgets) if (auto* running = tab->findChild<QPropertyAnimation*>("tabSlide")) { running->stop(); delete running; }
    updateTabGeometry(); // full re-layout: tabs jump to their final slots...
    for (size_t i = 0; i < widgets.size(); ++i) {
        const QPoint finalPos = widgets[i]->pos();
        widgets[i]->move(before[i]); // ...and slide there from where they were
        slideTo(widgets[i], finalPos, 200);
    }
    // When the slides are done, lay everything out once more so no tab can stay off its slot.
    QTimer::singleShot(260, this, [this] { updateTabGeometry(); });
    if (target != current) emit tabsReordered();
}

void TabsBar::updateTabGeometry() {
    // Polish first: tab label fonts come from style sheets, and an unpolished
    // size hint clips a single tab's name.
    for(auto* tab:m_tabsContainer->findChildren<QWidget*>())tab->ensurePolished();
    m_tabsLayout->invalidate();
    const int contentWidth = m_tabsLayout->sizeHint().width();
    m_tabsContainer->resize(contentWidth,m_tabsContainer->height());
    m_tabsLayout->activate();
    auto* scroll=findChild<QScrollArea*>("canvasTabsScroll");
    // Show short tab lists whole (no gap before "+"); long lists scroll.
    scroll->setMinimumWidth(std::min(contentWidth,520));
    const auto margins=m_mainLayout->contentsMargins();
    const int chrome=margins.left()+margins.right()+m_mainLayout->spacing()+m_addTabBtn->width();
    setMinimumWidth(std::min(contentWidth,520)+chrome);
    setMaximumWidth(contentWidth+chrome);
    for(auto* tab:m_tabsContainer->findChildren<TabItemWidget*>())if(tab->getId()==m_activeTabId)scroll->ensureWidgetVisible(tab,0,0);
}

} // namespace UI

#include "TabsBar.moc"
