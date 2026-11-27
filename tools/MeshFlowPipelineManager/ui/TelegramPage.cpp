#include "TelegramPage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "modules/Remote/RemoteService.h"
#include <QCheckBox>
#include <QDesktopServices>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QPushButton* button(const QString& text,QWidget* parent) {
    auto* b=new QPushButton(text,parent);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoDefault(false);
    return b;
}
QHBoxLayout* buttonRow(std::initializer_list<QPushButton*> buttons) {
    auto* row=new QHBoxLayout;
    for(auto* b:buttons)row->addWidget(b);
    row->addStretch(1);
    return row;
}
}

TelegramPage::TelegramPage(Remote::RemoteService& service,QWidget* parent):QWidget(parent),m_service(service) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("link","Telegram Bot","MeshFlow Remote: notifications and the state of the pipeline on your phone.",&m_chip));
    auto* body=new QWidget(this);
    auto* column=new QVBoxLayout(body);
    column->setContentsMargins(18,16,18,16);
    column->setSpacing(12);

    auto* connection=new QGroupBox("Connection",body);
    auto* connectionLayout=new QVBoxLayout(connection);
    m_state=new QLabel(connection);
    m_state->setTextFormat(Qt::PlainText);
    connectionLayout->addWidget(m_state);
    m_message=makeMutedLabel({},connection);
    connectionLayout->addWidget(m_message);
    m_start=button("Start Bot",connection);
    m_stop=button("Stop Bot",connection);
    m_test=button("Test Connection",connection);
    m_send=button("Send Test Notification",connection);
    m_open=button("Open in Telegram",connection);
    auto* activity=button("Show Activity",connection);
    connectionLayout->addLayout(buttonRow({m_start,m_stop,m_test,m_send,m_open,activity}));
    connectionLayout->addWidget(makeMutedLabel("A started bot starts again with MeshFlow and runs while MeshFlow runs (also hidden in the notification area). "
                                               "Close the old MeshFlow Remote program: two readers of one bot conflict.",connection));
    column->addWidget(connection);

    auto* access=new QGroupBox("Access",body);
    auto* form=new QFormLayout(access);
    m_token=new QLineEdit(access);
    m_token->setEchoMode(QLineEdit::Password);
    form->addRow("Bot token",m_token);
    const auto number=[access](bool negative) {
        auto* edit=new QLineEdit(access);
        edit->setValidator(new QRegularExpressionValidator(QRegularExpression(negative?"-?[0-9]{1,18}":"[0-9]{1,18}"),edit));
        return edit;
    };
    m_user=number(false);
    form->addRow("Authorized User ID",m_user);
    m_chat=number(true);
    form->addRow("Authorized Chat ID",m_chat);
    auto* store=button("Save",access);
    auto* import=button("Import from MeshFlow Remote",access);
    m_forget=button("Forget Token",access);
    form->addRow(buttonRow({store,import,m_forget}));
    form->addRow(makeMutedLabel("The token is kept in the Windows Credential Manager and is never shown again. Only this user in this chat is answered; "
                                "everyone else is ignored.",access));
    column->addWidget(access);

    auto* notify=new QGroupBox("Notifications",body);
    auto* notifyLayout=new QVBoxLayout(notify);
    m_success=new QCheckBox("A task completed",notify);
    m_failure=new QCheckBox("A task failed",notify);
    m_queue=new QCheckBox("The task queue came to an end",notify);
    m_details=new QCheckBox("Include pack names and error text (file paths are removed)",notify);
    for(auto* box:{m_success,m_failure,m_queue,m_details}) {
        notifyLayout->addWidget(box);
        connect(box,&QCheckBox::clicked,this,[this]{save();});
    }
    notifyLayout->addWidget(makeMutedLabel("Reported tasks are the same as for the desktop popups: changes to files or listings, tasks over 10 seconds and the "
                                           "Blender pipeline. Without the last option only the task type, result and duration are sent.",notify));
    auto* liveRow=new QHBoxLayout;
    m_live=new QCheckBox("Live progress: one silent message, updated while something runs",notify);
    m_interval=new QSpinBox(notify);
    m_interval->setRange(10,600);
    m_interval->setSuffix(" s");
    m_interval->setToolTip("Pause between updates of the live message");
    liveRow->addWidget(m_live);
    liveRow->addWidget(m_interval);
    liveRow->addStretch(1);
    notifyLayout->addLayout(liveRow);
    connect(m_live,&QCheckBox::clicked,this,[this]{save();});
    connect(m_interval,&QSpinBox::editingFinished,this,[this]{save();});
    column->addWidget(notify);

    auto* control=new QGroupBox("Control",body);
    auto* controlLayout=new QVBoxLayout(control);
    m_control=new QCheckBox("Allow control of the task queue from Telegram",control);
    controlLayout->addWidget(m_control);
    controlLayout->addWidget(makeMutedLabel("Pause, resume, stop and retry, each confirmed with a one-time button in the chat. Queues with Fab draft steps "
                                            "can only be started on the computer; nothing is ever submitted for review.",control));
    connect(m_control,&QCheckBox::clicked,this,[this](bool on){
        if(on && QMessageBox::question(this,"Telegram Bot","Let the authorized Telegram user start and stop the task queue on this computer?")!=QMessageBox::Yes)
            m_control->setChecked(false);
        save();
    });
    column->addWidget(control);

    auto* commands=new QGroupBox("Commands",body);
    auto* commandLayout=new QVBoxLayout(commands);
    commandLayout->addWidget(makeMutedLabel("/status  running tasks      /queue  task queue      /packs  asset packs      /pack N  one pack\n"
                                            "/stats  statistics      /ping      /help\n\n"
                                            "With control allowed: /control      /pause      /resume      /stop      /retry N",commands));
    column->addWidget(commands);
    column->addStretch(1);
    layout->addWidget(body,1);

    connect(store,&QPushButton::clicked,this,[this]{if(save())m_message->setText("Saved.");});
    connect(import,&QPushButton::clicked,this,[this]{
        QString message;
        m_service.importPrototype(&message);
        loadFields();
        m_message->setText(message);
    });
    connect(m_forget,&QPushButton::clicked,this,[this]{
        if(QMessageBox::question(this,"Telegram Bot","Delete the stored bot token and stop the bot?")!=QMessageBox::Yes)return;
        m_service.forgetToken();
        m_message->setText("The token was deleted.");
    });
    connect(m_start,&QPushButton::clicked,this,[this]{
        if(!save())return;
        QString error;
        m_message->setText(m_service.start(&error)?QString():error);
    });
    connect(m_stop,&QPushButton::clicked,this,[this]{m_service.stop();m_message->setText("Stopped. It will not start with MeshFlow until you start it again.");});
    connect(m_test,&QPushButton::clicked,this,[this]{
        const QString typed=m_token->text().trimmed();
        if(!save(false))return;
        m_message->setText("Checking…");
        m_service.testConnection(typed);
    });
    connect(m_send,&QPushButton::clicked,this,[this]{
        QString error;
        m_message->setText(m_service.sendTest(&error)?QStringLiteral("Test notification queued; see Bot Activity."):error);
    });
    connect(m_open,&QPushButton::clicked,this,[this]{
        if(!m_service.bot().username().isEmpty())QDesktopServices::openUrl(QUrl(QStringLiteral("https://t.me/")+m_service.bot().username()));
    });
    connect(activity,&QPushButton::clicked,this,&TelegramPage::activityRequested);
    connect(&m_service,&Remote::RemoteService::changed,this,&TelegramPage::refresh);
    connect(&m_service,&Remote::RemoteService::connectionChecked,this,[this](bool,const QString& message){m_message->setText(message);});
    loadFields();
    refresh();
}

void TelegramPage::loadFields() {
    const auto s=m_service.settings();
    m_user->setText(s.userId?QString::number(s.userId):QString());
    m_chat->setText(s.chatId?QString::number(s.chatId):QString());
    m_success->setChecked(s.notifySuccess);
    m_failure->setChecked(s.notifyFailure);
    m_queue->setChecked(s.notifyQueue);
    m_details->setChecked(s.details);
    m_live->setChecked(s.liveProgress);
    m_interval->setValue(s.liveInterval);
    m_control->setChecked(s.control);
    refresh();
}

bool TelegramPage::save(bool showError) {
    auto s=m_service.settings();
    s.userId=m_user->text().toLongLong();
    s.chatId=m_chat->text().toLongLong();
    s.notifySuccess=m_success->isChecked();
    s.notifyFailure=m_failure->isChecked();
    s.notifyQueue=m_queue->isChecked();
    s.details=m_details->isChecked();
    s.liveProgress=m_live->isChecked();
    s.liveInterval=m_interval->value();
    s.control=m_control->isChecked();
    QString error;
    if(!m_service.apply(s,m_token->text().trimmed(),&error)) {
        if(showError)QMessageBox::warning(this,"Telegram Bot",error);
        else m_message->setText(error);
        return false;
    }
    m_token->clear();
    refresh();
    return true;
}

void TelegramPage::refresh() {
    using State=Remote::TelegramBot::State;
    const auto state=m_service.bot().state();
    const bool running=m_service.bot().isRunning();
    setChip(m_chip,state==State::Online?QStringLiteral("Online"):state==State::Connecting?QStringLiteral("Connecting"):state==State::Offline?QStringLiteral("Offline")
                   :state==State::Error?QStringLiteral("Error"):QStringLiteral("Stopped"),
            state==State::Online?ChipState::Ready:state==State::Connecting?ChipState::Busy:state==State::Offline?ChipState::Warning
            :state==State::Error?ChipState::Error:ChipState::Idle);
    m_state->setText(QStringLiteral("%1      Delivered %2  ·  Waiting %3  ·  Not delivered %4").arg(m_service.bot().statusText())
                         .arg(m_service.deliveredCount()).arg(m_service.pending()).arg(m_service.failedCount()));
    m_token->setPlaceholderText(m_service.hasToken()?QStringLiteral("A token is stored — type only to replace it"):QStringLiteral("Paste the token from @BotFather"));
    m_start->setEnabled(!running);
    m_stop->setEnabled(running || m_service.settings().enabled);
    m_send->setEnabled(running);
    m_open->setEnabled(!m_service.bot().username().isEmpty());
    m_forget->setEnabled(m_service.hasToken());
}
}
