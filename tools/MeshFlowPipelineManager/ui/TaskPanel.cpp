#include "TaskPanel.h"
#include "FlowBar.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "core/ToolDispatcher.h"
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QString clock(qint64 ms) {
    const qint64 s=ms/1000;
    return s>=3600?QStringLiteral("%1:%2:%3").arg(s/3600).arg((s/60)%60,2,10,QChar('0')).arg(s%60,2,10,QChar('0'))
                  :QStringLiteral("%1:%2").arg(s/60,2,10,QChar('0')).arg(s%60,2,10,QChar('0'));
}
}

TaskPanel::TaskPanel(ToolDispatcher& dispatcher,QWidget* parent):QFrame(parent),m_dispatcher(dispatcher) {
    setObjectName("taskPanel");
    setAttribute(Qt::WA_StyledBackground);
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(14,8,14,10);
    layout->setSpacing(6);
    auto* header=new QHBoxLayout;
    auto* title=new QLabel(QStringLiteral("Tasks"),this);
    title->setObjectName("taskPanelTitle");
    header->addWidget(title);
    m_counter=makeChip(QString(),ChipState::Idle,this);
    header->addWidget(m_counter);
    header->addStretch(1);
    auto* hint=makeMutedLabel(QStringLiteral("Buttons and agent jobs"),this);
    hint->setWordWrap(false);
    header->addWidget(hint);
    m_emergency=new QPushButton(this);
    m_emergency->setCursor(Qt::PointingHandCursor);
    m_emergency->setFocusPolicy(Qt::NoFocus); // never pressed by a stray Enter
    header->addWidget(m_emergency);
    connect(m_emergency,&QPushButton::clicked,this,&TaskPanel::emergencyRequested);
    connect(&m_dispatcher,&ToolDispatcher::haltedChanged,this,&TaskPanel::showHalted);
    showHalted(m_dispatcher.halted());
    layout->addLayout(header);

    auto* grid=new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(4);
    grid->setColumnStretch(1,1);
    const int count=qMax(1,m_dispatcher.maxConcurrentCalls());
    for(int i=0;i<count;++i) {
        Slot slot;
        slot.title=new QLabel(this);
        slot.title->setMinimumWidth(260);
        slot.title->setTextFormat(Qt::PlainText);
        slot.bar=new FlowBar(this);
        slot.bar->setFixedHeight(10);
        slot.elapsed=new QLabel(this);
        slot.elapsed->setMinimumWidth(56);
        slot.elapsed->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        slot.cancel=new QToolButton(this);
        slot.cancel->setText(QStringLiteral("Cancel"));
        slot.cancel->setStyleSheet(
            "QToolButton{background:#1d3350;color:#e6eef7;border:0;border-radius:6px;padding:4px 14px;}"
            "QToolButton:hover{background:#27456b;}"
            "QToolButton:disabled{background:#121d2b;color:#46586f;}");
        slot.detail=makeMutedLabel(QString(),this);
        slot.detail->setTextFormat(Qt::PlainText);
        slot.detail->setMinimumWidth(1);
        const int row=i*2;
        grid->addWidget(slot.title,row,0);
        grid->addWidget(slot.bar,row,1);
        grid->addWidget(slot.elapsed,row,2);
        grid->addWidget(slot.cancel,row,3);
        grid->addWidget(slot.detail,row+1,0,1,4);
        m_slots<<slot;
        connect(slot.cancel,&QToolButton::clicked,this,[this,i]{if(m_slots[i].call)m_slots[i].call->cancel();});
        showIdle(m_slots[i]);
    }
    layout->addLayout(grid);

    connect(&m_dispatcher,&ToolDispatcher::callStarted,this,&TaskPanel::track);
    m_timer=new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer,&QTimer::timeout,this,&TaskPanel::tick);
    m_timer->start();
    updateHeader();
}

QString TaskPanel::titleOf(const QString& toolId) const {
    const auto descriptor=m_dispatcher.registry().descriptor(toolId);
    return descriptor && !descriptor->title.isEmpty()?descriptor->title:toolId;
}

void TaskPanel::track(ToolCall* call) {
    m_queue<<call;
    connect(call,&ToolCall::started,this,[this,call]{place(call);});
    connect(call,&ToolCall::progress,this,[this,call](const ToolProgress& p){
        for(auto& slot:m_slots) {
            if(slot.call!=call)continue;
            slot.bar->setProgress(qBound(0.0,p.overall,1.0));
            QString text=p.current;
            if(p.filesTotal>0)text+=QStringLiteral("  ·  %1/%2 files").arg(p.filesDone).arg(p.filesTotal);
            if(!text.trimmed().isEmpty())slot.detail->setText(text.trimmed());
        }
    });
    connect(call,&ToolCall::logMessage,this,[this,call](LogLevel,const QString& message){
        for(auto& slot:m_slots)if(slot.call==call)slot.detail->setText(message.section('\n',0,0).left(240));
    });
    connect(call,&ToolCall::finished,this,[this,call](const ToolResult& result){release(call,result.ok,result.cancelled,result.error);});
    updateHeader();
}

void TaskPanel::place(ToolCall* call) {
    m_queue.removeAll(call);
    for(auto& slot:m_slots) {
        if(slot.call)continue;
        slot.call=call;
        slot.tool=call->toolId();
        slot.timer.start();
        const QString who=call->caller()==Caller::Agent?QStringLiteral("Agent"):QStringLiteral("UI");
        slot.title->setText(QStringLiteral("%1 · %2").arg(who,titleOf(slot.tool)));
        slot.title->setToolTip(slot.tool);
        slot.detail->setText(QStringLiteral("Running…"));
        slot.bar->setState(FlowBar::State::Running);
        slot.bar->setProgress(-1); // unknown until the first progress report
        slot.elapsed->setText(clock(0));
        setResting(slot,false);
        break;
    }
    updateHeader();
}

void TaskPanel::release(ToolCall* call,bool ok,bool cancelled,const QString& error) {
    m_queue.removeAll(call);
    for(auto& slot:m_slots) {
        if(slot.call!=call)continue;
        const QString took=clock(slot.timer.elapsed());
        slot.call=nullptr;
        slot.bar->setState(ok?FlowBar::State::Done:cancelled?FlowBar::State::Idle:FlowBar::State::Failed);
        setResting(slot,true);
        slot.title->setText(QStringLiteral("Idle  (last: %1)").arg(titleOf(slot.tool)));
        slot.detail->setText(ok?QStringLiteral("Done in %1").arg(took)
                               :cancelled?QStringLiteral("Cancelled after %1").arg(took)
                               :QStringLiteral("Failed after %1: %2").arg(took,error.section('\n',0,0).left(220)));
        slot.elapsed->clear();
    }
    updateHeader();
}

void TaskPanel::showIdle(Slot& slot) {
    slot.call=nullptr;
    slot.title->setText(QStringLiteral("Idle"));
    slot.detail->clear();
    slot.elapsed->clear();
    slot.bar->setState(FlowBar::State::Idle);
    setResting(slot,true);
}
void TaskPanel::setResting(Slot& slot,bool resting) {
    slot.bar->setDimmed(resting);
    slot.title->setStyleSheet(resting?QStringLiteral("color:#6c829c;"):QString());
    slot.detail->setStyleSheet(resting?QStringLiteral("color:#53687f;"):QString());
    slot.cancel->setEnabled(!resting);
    slot.cancel->setCursor(resting?Qt::ArrowCursor:Qt::PointingHandCursor);
}

void TaskPanel::updateHeader() {
    int running=0;
    for(const auto& slot:m_slots)running+=slot.call?1:0;
    m_queue.removeAll(nullptr);
    const int queued=int(m_queue.size());
    QString text=QStringLiteral("Running %1/%2").arg(running).arg(m_slots.size());
    if(queued)text+=QStringLiteral("  ·  Queued %1").arg(queued);
    setChip(m_counter,text,running?ChipState::Busy:queued?ChipState::Warning:ChipState::Idle);
}

void TaskPanel::showHalted(bool halted) {
    m_emergency->setText(halted?QStringLiteral("STOPPED · Release"):QStringLiteral("Emergency Stop"));
    m_emergency->setToolTip(halted?QStringLiteral("Agent work and the task queue are blocked. Press to allow them again.")
                                  :QStringLiteral("Stop the task queue, every running task and the Unreal / UEFN jobs"));
    m_emergency->setStyleSheet(halted
        ?QStringLiteral("QPushButton{background:#f5b84b;color:#1d1402;border:0;border-radius:6px;padding:4px 14px;font-weight:700;}")
        :QStringLiteral("QPushButton{background:#b4232f;color:#ffffff;border:0;border-radius:6px;padding:4px 14px;font-weight:700;}"
                        "QPushButton:hover{background:#d62f3d;}"));
}

void TaskPanel::tick() {
    for(auto& slot:m_slots)if(slot.call)slot.elapsed->setText(clock(slot.timer.elapsed()));
}
}
