#include "AiAssistantPanel.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "core/ToolDispatcher.h"
#include <QDir>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QTime>
#include <QToolButton>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QString callerName(Caller caller) {return caller==Caller::Agent?QStringLiteral("Agent"):caller==Caller::Ui?QStringLiteral("UI"):QStringLiteral("Test");}
}
AiAssistantPanel::AiAssistantPanel(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    setObjectName("aiPanel");
    setAttribute(Qt::WA_StyledBackground);
    setMinimumWidth(230);
    // Fixed block: the content scrolls inside the panel when the window is short.
    auto* outer=new QVBoxLayout(this);
    outer->setContentsMargins(0,0,0,0);
    auto* content=new QWidget;
    auto* layout=new QVBoxLayout(content);
    outer->addWidget(makeScrollPane(content,this));
    layout->setContentsMargins(12,12,12,12);
    layout->setSpacing(10);

    auto* header=new QHBoxLayout;
    auto* icon=new QLabel(this);
    icon->setPixmap(Theme::icon("sparkle",18,"#00d2ff").pixmap(18,18));
    header->addWidget(icon);
    auto* title=new QLabel("AI Assistant",this);
    title->setObjectName("cardTitle");
    header->addWidget(title,1);
    auto* collapse=new QToolButton(this);
    collapse->setIcon(Theme::icon("chevron-right",14));
    collapse->setToolTip("Hide the AI Assistant panel");
    collapse->setCursor(Qt::PointingHandCursor);
    connect(collapse,&QToolButton::clicked,this,&AiAssistantPanel::collapseRequested);
    header->addWidget(collapse);
    layout->addLayout(header);
    auto* statusRow=new QHBoxLayout;
    statusRow->addWidget(makeChip("Not Connected",ChipState::Idle,this));
    statusRow->addStretch(1);
    layout->addLayout(statusRow);
    layout->addWidget(makeMutedLabel(
        "No AI provider is configured. When one is connected, the assistant will work only through the registered "
        "MeshFlow tools — the same ones the buttons use — and only inside the folders you choose here.",this));

    auto* toolsTitle=new QLabel("Tools offered to an agent",this);
    toolsTitle->setObjectName("cardTitle");
    layout->addWidget(toolsTitle);
    auto* tools=new QListWidget(this);
    tools->setSelectionMode(QAbstractItemView::NoSelection);
    tools->setFocusPolicy(Qt::NoFocus);
    auto offered=dispatcher.registry().tools();
    std::stable_sort(offered.begin(),offered.end(),[](const ToolDescriptor& a,const ToolDescriptor& b){return a.available>b.available;});
    for(const auto& tool:std::as_const(offered)) {
        QString note=!tool.available?QStringLiteral("not connected"):tool.requiresConfirmation?QStringLiteral("needs your confirmation"):QStringLiteral("read-only");
        auto* item=new QListWidgetItem(QStringLiteral("%1\n%2").arg(tool.id,note),tools);
        item->setForeground(tool.available?Theme::text:Theme::idle);
    }
    tools->setMaximumHeight(200);
    layout->addWidget(tools);

    auto* foldersTitle=new QLabel("Granted folders",this);
    foldersTitle->setObjectName("cardTitle");
    layout->addWidget(foldersTitle);
    m_folders=makeMutedLabel({},this);
    m_folders->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_folders);

    auto* traceTitle=new QLabel("Tool calls",this);
    traceTitle->setObjectName("cardTitle");
    layout->addWidget(traceTitle);
    m_trace=new QListWidget(this);
    m_trace->setSelectionMode(QAbstractItemView::NoSelection);
    m_trace->setFocusPolicy(Qt::NoFocus);
    m_trace->setMinimumHeight(120);
    layout->addWidget(m_trace,1);
    connect(&dispatcher,&ToolDispatcher::callStarted,this,[this](ToolCall* call){
        m_trace->addItem(QStringLiteral("%1  %2 → %3").arg(QTime::currentTime().toString("HH:mm:ss"),callerName(call->caller()),call->toolId()));
        m_trace->scrollToBottom();
    });
    connect(&dispatcher,&ToolDispatcher::callFinished,this,[this](const QString& id,const ToolResult& result){
        auto* item=new QListWidgetItem(QStringLiteral("%1  %2 %3").arg(QTime::currentTime().toString("HH:mm:ss"),id,
            result.ok?QStringLiteral("done"):result.cancelled?QStringLiteral("cancelled"):QStringLiteral("failed")),m_trace);
        item->setForeground(result.ok?Theme::ok:result.cancelled?Theme::warning:Theme::error);
        m_trace->scrollToBottom();
    });

    auto* input=new QLineEdit(this);
    input->setPlaceholderText("Connect an AI provider to chat");
    input->setEnabled(false);
    layout->addWidget(input);
    refreshGrantedFolders();
}
void AiAssistantPanel::refreshGrantedFolders() {
    QStringList lines;
    for(const auto& root:m_dispatcher.pathPolicy().allowedRoots())lines<<QDir::toNativeSeparators(root);
    m_folders->setText(lines.isEmpty()?QStringLiteral("None yet — choosing a project folder in Package Builder grants it."):lines.join('\n'));
}
}
