#include "NavigationPanel.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "core/PipelineCatalog.h"
#include <QButtonGroup>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
NavigationPanel::NavigationPanel(QWidget* parent):QWidget(parent) {
    setObjectName("navPanel");
    setAttribute(Qt::WA_StyledBackground);
    setMinimumWidth(170);
    // The panel is a fixed block; its buttons scroll inside it when the window is short.
    // The application name lives in the window header, not here.
    auto* outer=new QVBoxLayout(this);
    outer->setContentsMargins(0,0,0,0);
    auto* content=new QWidget;
    auto* layout=new QVBoxLayout(content);
    layout->setContentsMargins(10,6,10,12);
    layout->setSpacing(2);
    outer->addWidget(makeScrollPane(content,this));

    m_group=new QButtonGroup(this);
    m_group->setExclusive(true);
    for(const auto& section:Pipeline::sections()) {
        auto* label=new QLabel(section.toUpper(),this);
        label->setObjectName("navSection");
        layout->addWidget(label);
        for(const auto& module:Pipeline::inSection(section)) {
            auto* button=new QPushButton(module.title,this);
            button->setObjectName("navButton");
            button->setCheckable(true);
            button->setCursor(Qt::PointingHandCursor);
            button->setIcon(Theme::icon(module.icon,16));
            button->setIconSize(QSize(16,16));
            button->setToolTip(module.summary);
            m_group->addButton(button);
            m_buttons.insert(module.id,button);
            layout->addWidget(button);
            const QString id=module.id;
            connect(button,&QPushButton::clicked,this,[this,id]{emit pageRequested(id);});
        }
    }
    layout->addStretch(1);
}
void NavigationPanel::setCurrent(const QString& pageId) {
    if(auto* button=m_buttons.value(pageId)) {button->setChecked(true);return;}
    // A page without its own entry (e.g. the Prompt Modifier stage): clear the selection.
    m_group->setExclusive(false);
    for(auto* b:std::as_const(m_buttons))b->setChecked(false);
    m_group->setExclusive(true);
}
}
