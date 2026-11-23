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
class HeaderModeButton final : public QPushButton {
public:
    explicit HeaderModeButton(QWidget* parent) : QPushButton(parent) {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        setProperty("i18nKeepText", true);
    }
    int labelWidth() const {
        return qMax(fontMetrics().horizontalAdvance("Direct"), fontMetrics().horizontalAdvance("Batch")) + 6;
    }
    bool compact() const { return m_compact; }
    void setCompact(bool compact) {
        if (m_compact == compact) return;
        m_compact = compact;
        updateLabel();
    }
    void setBatch(bool batch) {
        m_batch = batch;
        updateLabel();
    }
    QSize sizeHint() const override {
        // The style reserves 56 px on the right for the switch and 12 px on the left.
        return {12 + iconSize().width() + 56 + 2 + (m_compact ? 0 : labelWidth()), 40};
    }
    QSize minimumSizeHint() const override { return sizeHint(); }
private:
    void updateLabel() { setText(m_compact ? QString{} : m_batch ? QString("Batch") : QString("Direct")); }
    bool m_batch{false};
    bool m_compact{false};
};
// Keep essential window controls reachable at narrow widths. Overflow actions
// forward to the original buttons, so shortcuts, menus and signals stay intact.
class HeaderActionRow final : public QWidget {
public:
    using QWidget::QWidget;
    // media: always lives in the "More tools" menu. tools: the group "Hide tools" collapses. folder: the "More" button goes right after it.
    void enableOverflow(const QList<QPushButton*>& optional,QWidget* folder,QWidget* decoration,QPushButton* media,
                        const QList<QWidget*>& tools,QPushButton* hideTools,HeaderModeButton* modeButton=nullptr) {
        m_arranging=true;
        m_decoration=decoration;
        m_modeButton=modeButton;
        m_tools=tools;m_media=media;
        connect(hideTools,&QPushButton::clicked,this,[this]{setToolsHidden(true);});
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
        row->insertWidget(row->indexOf(folder)+1,m_more);
        media->hide();
        // Same circle size as the More tools button.
        hideTools->setIcon(VectorIcons::get(IconType::HideTools,20,"#94a3b8","#94a3b8","#94a3b8"));
        hideTools->setIconSize(m_more->iconSize());
        m_showTools=m_menu->addAction(VectorIcons::get(IconType::ShowTools,20,"#94a3b8","#94a3b8","#94a3b8"),"Show tools");
        connect(m_showTools,&QAction::triggered,this,[this]{setToolsHidden(false);});
        m_showTools->setVisible(false);
        m_menu->addSeparator();
        m_actions.fill(nullptr,optional.size());
        const auto addOptional=[&](int index){
            auto* source=optional[index];
            auto* action=m_menu->addAction(source->icon(),source->toolTip());
            if(source->menu())action->setMenu(source->menu());
            else connect(action,&QAction::triggered,source,&QPushButton::click);
            m_actions[index]=action;
        };
        // Notifications go to the very bottom, after the media panel item.
        int notifications=-1;
        for(int i=0;i<optional.size();++i) {
            if(optional[i]->objectName()=="notificationsToggleButton"){notifications=i;continue;}
            addOptional(i);
        }
        m_mediaAction=m_menu->addAction(media->icon(),"Show / hide media panel");
        m_mediaAction->setCheckable(true);
        connect(m_mediaAction,&QAction::triggered,media,&QPushButton::click);
        if(notifications>=0)addOptional(notifications);
        connect(m_menu,&QMenu::aboutToShow,this,[this]{
            m_mediaAction->setChecked(m_media->isChecked());m_mediaAction->setIcon(m_media->icon());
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
    bool forced(QWidget* w) const { return m_toolsHidden&&m_tools.contains(w); }
    void arrange() {
        if(!m_more || m_arranging)return;
        m_arranging=true;
        auto* row=static_cast<QHBoxLayout*>(layout());
        const int step=row->spacing();
        int needed=row->minimumSize().width();
        if(!m_more->isHidden())needed-=m_more->width()+step;
        if(m_toolsHidden)for(auto* w:m_tools)if(!w->isHidden())needed-=w->width()+step;
        for(auto* button:m_optional)if(button->isHidden()&&!forced(button))needed+=qMax(button->minimumWidth(),button->minimumSizeHint().width())+step;
        needed+=m_more->width()+step; // the More button is always shown (media panel lives in it)
        if(m_decoration->isHidden())needed+=m_decoration->sizeHint().width()+step;
        if (m_modeButton) {
            const int labelWidth = m_modeButton->labelWidth();
            // Compute the full width from either layout so repeated layout requests cannot flip the label.
            if (m_modeButton->compact()) needed += labelWidth;
            const bool compact = needed > width();
            m_modeButton->setCompact(compact);
            if (compact) needed -= labelWidth;
        }
        int hidden=0;
        QList<QPushButton*> overflowed;
        for(auto* button:m_optional) {
            if(forced(button))continue;
            if(needed<=width())break;
            needed-=qMax(button->minimumWidth(),button->minimumSizeHint().width())+step;
            overflowed.push_back(button);++hidden;
        }
        for(int i=0;i<m_optional.size();++i) {
            auto* button=m_optional[i];
            const bool hide=forced(button)||overflowed.contains(button);
            button->setVisible(!hide);
            m_actions[i]->setVisible(overflowed.contains(button)||forced(button));
            m_actions[i]->setEnabled(button->isEnabled());
            m_actions[i]->setCheckable(button->isCheckable());
            m_actions[i]->setChecked(button->isChecked());
        }
        for(auto* w:m_tools)if(!m_optional.contains(qobject_cast<QPushButton*>(w)))w->setVisible(!m_toolsHidden);
        m_showTools->setVisible(m_toolsHidden);
        m_decoration->setVisible(needed<=width());
        m_more->setVisible(true);m_arranging=false;
    }
    void setToolsHidden(bool hidden) { m_toolsHidden=hidden;arrange(); }
    QList<QWidget*> m_tools;
    QPushButton* m_media=nullptr;
    QAction* m_mediaAction=nullptr;
    QAction* m_showTools=nullptr;
    bool m_toolsHidden=false;
    QList<QPushButton*> m_optional;
    QList<QAction*> m_actions;
    QPushButton* m_more=nullptr;
    QMenu* m_menu=nullptr;
    QWidget* m_decoration=nullptr;
    HeaderModeButton* m_modeButton=nullptr;
    bool m_arranging=false;
    int m_layoutPasses=0;
};
}
