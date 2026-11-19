#include "DashboardPage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "core/PipelineCatalog.h"
#include "core/ToolRegistry.h"
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
DashboardPage::DashboardPage(const ToolRegistry& registry,QWidget* parent):QWidget(parent) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("home","Dashboard",
        "Pipeline from concept to marketplace. Stages that are not connected yet open a description of what they will do."));

    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(18,16,18,16);
    bodyLayout->setSpacing(14);

    auto* chainBox=new QGroupBox("Pipeline",body);
    auto* chainScroll=new QScrollArea(chainBox);
    chainScroll->setWidgetResizable(true);
    chainScroll->setFrameShape(QFrame::NoFrame);
    chainScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* chain=new QWidget(chainScroll);
    auto* chainRow=new QHBoxLayout(chain);
    chainRow->setContentsMargins(2,4,2,6);
    chainRow->setSpacing(6);
    const auto stages=Pipeline::chain();
    for(int i=0;i<stages.size();++i) {
        const auto* module=Pipeline::find(stages[i]);
        if(!module)continue;
        auto* card=makeCard(chain);
        card->setProperty("active",module->status==ModuleStatus::Ready);
        card->setMinimumWidth(128);
        card->setToolTip(module->summary);
        auto* cardLayout=new QVBoxLayout(card);
        cardLayout->setContentsMargins(12,12,12,12);
        cardLayout->setSpacing(8);
        auto* icon=new QLabel(card);
        icon->setPixmap(Theme::icon(module->icon,24,module->status==ModuleStatus::Ready?"#00d2ff":"#8a929c").pixmap(24,24));
        cardLayout->addWidget(icon);
        auto* title=new QLabel(module->title,card);
        title->setObjectName("cardTitle");
        title->setWordWrap(true);
        cardLayout->addWidget(title);
        auto* chipRow=new QHBoxLayout;
        chipRow->addWidget(makeChip(Pipeline::statusText(module->status),module->status==ModuleStatus::Ready?ChipState::Ready:ChipState::Idle,card));
        chipRow->addStretch(1);
        cardLayout->addLayout(chipRow);
        cardLayout->addStretch(1);
        auto* open=new QPushButton(module->status==ModuleStatus::Ready?"Open":"Details",card);
        if(module->status==ModuleStatus::Ready)UI::Design::role(open,"primary");
        open->setCursor(Qt::PointingHandCursor);
        cardLayout->addWidget(open);
        const QString id=module->id;
        connect(open,&QPushButton::clicked,this,[this,id]{emit pageRequested(id);});
        chainRow->addWidget(card,1);
        if(i+1<stages.size()) {
            auto* arrow=new QLabel(chain);
            arrow->setPixmap(Theme::icon("chevron-right",16,"#4a525c").pixmap(16,16));
            chainRow->addWidget(arrow);
        }
    }
    chainScroll->setWidget(chain);
    chainScroll->setMinimumHeight(196);
    auto* chainBoxLayout=new QVBoxLayout(chainBox);
    chainBoxLayout->addWidget(chainScroll);
    bodyLayout->addWidget(chainBox);

    auto* toolsBox=new QGroupBox("Tool Registry",body);
    auto* toolsLayout=new QVBoxLayout(toolsBox);
    toolsLayout->addWidget(makeMutedLabel(
        "Every operation is a registered tool. The UI and a future AI assistant call the same tools through one dispatcher; "
        "operations of modules that are not connected are listed but cannot run.",toolsBox));
    const auto tools=registry.tools();
    auto* table=new QTableWidget(int(tools.size()),4,toolsBox);
    table->setHorizontalHeaderLabels({"Tool","Module","Status","Description"});
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    for(int row=0;row<tools.size();++row) {
        const auto& tool=tools[row];
        auto* id=new QTableWidgetItem(tool.id);
        id->setForeground(tool.available?Theme::text:Theme::muted);
        table->setItem(row,0,id);
        table->setItem(row,1,new QTableWidgetItem(tool.module));
        auto* status=new QTableWidgetItem(tool.available?(tool.writesFiles?"Available · writes files":"Available · read-only"):"Not Connected");
        status->setForeground(tool.available?Theme::ok:Theme::idle);
        table->setItem(row,2,status);
        table->setItem(row,3,new QTableWidgetItem(tool.available?tool.description:tool.unavailableReason));
    }
    toolsLayout->addWidget(table);
    bodyLayout->addWidget(toolsBox,1);
    layout->addWidget(body,1);
}
}
