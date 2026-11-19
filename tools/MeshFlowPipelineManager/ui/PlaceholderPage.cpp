#include "PlaceholderPage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "core/ToolRegistry.h"
#include <QGroupBox>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
PlaceholderPage::PlaceholderPage(const ModuleInfo& module,const ToolRegistry& registry,QWidget* parent,QWidget* extra):QWidget(parent) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    QLabel* chip=nullptr;
    layout->addWidget(makePageHeader(module.icon,module.title,module.summary,&chip));
    setChip(chip,Pipeline::statusText(module.status),module.status==ModuleStatus::Ready?ChipState::Ready:ChipState::Idle);

    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(18,16,18,16);
    bodyLayout->setSpacing(12);

    auto* notice=makeCard(body);
    auto* noticeLayout=new QVBoxLayout(notice);
    noticeLayout->setContentsMargins(14,12,14,12);
    auto* noticeTitle=new QLabel("This module is not connected yet",notice);
    noticeTitle->setObjectName("cardTitle");
    noticeLayout->addWidget(noticeTitle);
    noticeLayout->addWidget(makeMutedLabel(
        "MeshFlow v0.1 is a shell: this stage will be developed separately and then linked into the pipeline. "
        "Nothing on this page runs or simulates work.",notice));
    bodyLayout->addWidget(notice);

    if(!module.planned.isEmpty()) {
        auto* plannedBox=new QGroupBox("Planned capabilities",body);
        auto* plannedLayout=new QVBoxLayout(plannedBox);
        for(const auto& item:module.planned) {
            auto* line=new QLabel(QStringLiteral("•  ")+item,plannedBox);
            line->setWordWrap(true);
            plannedLayout->addWidget(line);
        }
        bodyLayout->addWidget(plannedBox);
    }
    if(!module.toolModule.isEmpty()) {
        const auto tools=registry.toolsOfModule(module.toolModule);
        auto* toolsBox=new QGroupBox("Reserved tools",body);
        auto* toolsLayout=new QVBoxLayout(toolsBox);
        if(tools.isEmpty())toolsLayout->addWidget(makeMutedLabel("No tools registered for this stage yet.",toolsBox));
        for(const auto& tool:tools) {
            auto* row=new QHBoxLayout;
            auto* name=new QLabel(QStringLiteral("<b>%1</b>  <span style='color:#8a929c'>%2</span>").arg(tool.id,tool.description),toolsBox);
            name->setWordWrap(true);
            row->addWidget(name,1);
            row->addWidget(makeChip(tool.available?"Available":"Not Connected",tool.available?ChipState::Ready:ChipState::Idle,toolsBox));
            toolsLayout->addLayout(row);
        }
        bodyLayout->addWidget(toolsBox);
    }
    if(extra)bodyLayout->addWidget(extra);
    bodyLayout->addStretch(1);
    layout->addWidget(body,1);
}
}
