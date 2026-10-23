#include "HeaderAppearance.h"
#pragma once
#include "UiDesign.h"
#include <QHBoxLayout>
#include <QMenu>
#include <QResizeEvent>

namespace UI {
class HeaderModuleButton final : public QPushButton {
public:
    using QPushButton::QPushButton;
    QSize sizeHint() const override { return layout()?layout()->sizeHint():QPushButton::sizeHint(); }
    QSize minimumSizeHint() const override { return layout()?layout()->minimumSize():QPushButton::minimumSizeHint(); }
};
// Keep essential window controls reachable at narrow widths. Overflow actions
// forward to the original buttons, so shortcuts, menus and signals stay intact.
class HeaderActionRow final : public QWidget {
public:
    using QWidget::QWidget;
    void enableOverflow(const QList<QPushButton*>& optional,QWidget* pinned,QWidget* decoration) {
        m_arranging=true;
        m_decoration=decoration;
        layout()->setSizeConstraint(QLayout::SetNoConstraint);
        setMinimumWidth(0);
        m_optional=optional;
        m_more=new QPushButton(this);m_more->setObjectName("headerOverflow");
        Design::iconButton(m_more,IconType::MoreDots);m_more->setToolTip("More tools");
        m_more->setIcon(VectorIcons::get(IconType::MoreDots,20,"#94a3b8","#94a3b8","#94a3b8"));
        m_more->setProperty("hideMenuIndicator",true);
        HeaderAppearance::button(m_more);
        m_menu=new QMenu(m_more);m_menu->setStyleSheet(Design::content());m_more->setMenu(m_menu);
        auto* row=static_cast<QHBoxLayout*>(layout());
        row->insertWidget(row->indexOf(pinned),m_more);
        for(auto* source:optional) {
            auto* action=m_menu->addAction(source->icon(),source->toolTip());
            if(source->menu())action->setMenu(source->menu());
            else connect(action,&QAction::triggered,source,&QPushButton::click);
            m_actions.push_back(action);
        }
        connect(m_menu,&QMenu::aboutToShow,this,[this]{
            for(int i=0;i<m_optional.size();++i) {
                m_actions[i]->setChecked(m_optional[i]->isChecked());
                m_actions[i]->setEnabled(m_optional[i]->isEnabled());
                m_actions[i]->setIcon(m_optional[i]->icon());
            }
        });
        m_arranging=false;arrange();
    }
    QSize minimumSizeHint() const override {return QSize(0,HeaderAppearance::size()+4);}
    int layoutPasses() const {return m_layoutPasses;}
protected:
    void resizeEvent(QResizeEvent* event) override { QWidget::resizeEvent(event);arrange(); }
    bool event(QEvent* event) override {
        const bool handled=QWidget::event(event);
        if(event->type()==QEvent::LayoutRequest){++m_layoutPasses;arrange();}
        return handled;
    }
private:
    void arrange() {
        if(!m_more || m_arranging)return;
        m_arranging=true;
        auto* row=static_cast<QHBoxLayout*>(layout());
        int needed=row->minimumSize().width();
        if(!m_more->isHidden())needed-=m_more->width()+row->spacing();
        for(auto* button:m_optional)if(button->isHidden())needed+=qMax(button->minimumWidth(),button->minimumSizeHint().width())+row->spacing();
        if(m_decoration->isHidden())needed+=m_decoration->sizeHint().width()+row->spacing();
        int hidden=0;
        for(int i=0;i<m_optional.size();++i) {
            if(needed<=width())break;
            auto* button=m_optional[i];
            needed-=qMax(button->minimumWidth(),button->minimumSizeHint().width())+row->spacing();
            if(!hidden)needed+=m_more->width()+row->spacing();
            ++hidden;
        }
        for(int i=0;i<m_optional.size();++i) {
            m_optional[i]->setVisible(i>=hidden);
            m_actions[i]->setVisible(m_optional[i]->isHidden());
            m_actions[i]->setEnabled(m_optional[i]->isEnabled());
            m_actions[i]->setCheckable(m_optional[i]->isCheckable());
            m_actions[i]->setChecked(m_optional[i]->isChecked());
        }
        m_decoration->setVisible(needed<=width());
        m_more->setVisible(hidden>0);m_arranging=false;
    }
    QList<QPushButton*> m_optional;
    QList<QAction*> m_actions;
    QPushButton* m_more=nullptr;
    QMenu* m_menu=nullptr;
    QWidget* m_decoration=nullptr;
    bool m_arranging=false;
    int m_layoutPasses=0;
};
}
