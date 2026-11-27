#include "BotActivityPage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "modules/Remote/RemoteService.h"
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QString kindTitle(const QString& kind) {
    static const QHash<QString,QString> titles={{"command","Command"},{"reply","Reply"},{"notification","Notification"},{"state","Connection"},{"rejected","Rejected"},{"action","Control"}};
    return titles.value(kind,kind);
}
}

BotActivityPage::BotActivityPage(Remote::RemoteService& service,QWidget* parent):QWidget(parent),m_service(service) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("console","Bot Activity","What the Telegram bot received, answered and sent.",&m_chip));
    auto* body=new QWidget(this);
    auto* column=new QVBoxLayout(body);
    column->setContentsMargins(18,16,18,16);
    column->setSpacing(12);

    auto* cards=new QGridLayout;
    cards->setSpacing(10);
    const QList<QPair<QString,QString>> figures={{"commands","Commands"},{"delivered","Messages delivered"},{"pending","Waiting to send"},
                                                 {"failed","Not delivered"},{"rejected","Strangers ignored"}};
    for(int i=0;i<figures.size();++i) {
        auto* card=makeCard(body);
        auto* inner=new QVBoxLayout(card);
        inner->setContentsMargins(14,10,14,10);
        auto* value=new QLabel(QStringLiteral("0"),card);
        value->setObjectName("statValue");
        inner->addWidget(value);
        inner->addWidget(makeMutedLabel(figures.at(i).second,card));
        m_cards.insert(figures.at(i).first,value);
        cards->addWidget(card,0,i);
    }
    column->addLayout(cards);

    auto* box=new QGroupBox("Journal",body);
    auto* inner=new QVBoxLayout(box);
    auto* controls=new QHBoxLayout;
    m_filter=new QComboBox(box);
    m_filter->addItem("Everything","");
    for(const auto* kind:{"command","reply","action","notification","state","rejected"})m_filter->addItem(kindTitle(kind),QString::fromLatin1(kind));
    controls->addWidget(m_filter);
    controls->addStretch(1);
    auto* clear=new QPushButton("Clear",box);
    clear->setCursor(Qt::PointingHandCursor);
    clear->setAutoDefault(false);
    controls->addWidget(clear);
    inner->addLayout(controls);
    m_table=new QTableWidget(0,4,box);
    m_table->setHorizontalHeaderLabels({"Time","Type","Message","Result"});
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
    m_table->setMinimumHeight(340);
    inner->addWidget(m_table);
    m_text=new QPlainTextEdit(box);
    m_text->setObjectName("log");
    m_text->setReadOnly(true);
    m_text->setPlaceholderText("Select a line to see the whole message");
    m_text->setFixedHeight(140);
    inner->addWidget(m_text);
    column->addWidget(box);
    column->addStretch(1);
    layout->addWidget(body,1);

    connect(m_filter,&QComboBox::currentIndexChanged,this,&BotActivityPage::refresh);
    connect(m_table,&QTableWidget::itemSelectionChanged,this,&BotActivityPage::showSelected);
    connect(clear,&QPushButton::clicked,this,[this]{
        if(QMessageBox::question(this,"Bot Activity","Clear the journal and its counters?")==QMessageBox::Yes)m_service.clearJournal();
    });
    connect(&m_service,&Remote::RemoteService::changed,this,[this]{if(isVisible())refresh();});
    refresh();
}

void BotActivityPage::showEvent(QShowEvent* event) {QWidget::showEvent(event);refresh();}

void BotActivityPage::refresh() {
    m_cards["commands"]->setText(QString::number(m_service.commandCount()));
    m_cards["delivered"]->setText(QString::number(m_service.deliveredCount()));
    m_cards["pending"]->setText(QString::number(m_service.pending()));
    m_cards["failed"]->setText(QString::number(m_service.failedCount()));
    m_cards["rejected"]->setText(QString::number(m_service.rejectedCount()));
    using State=Remote::TelegramBot::State;
    const auto state=m_service.bot().state();
    setChip(m_chip,m_service.bot().statusText().section(QStringLiteral(" · "),0,0),
            state==State::Online?ChipState::Ready:state==State::Offline?ChipState::Warning:state==State::Error?ChipState::Error:ChipState::Idle);
    const QString filter=m_filter->currentData().toString();
    const auto journal=m_service.journal();
    const QSignalBlocker blocker(m_table);
    m_table->setRowCount(0);
    for(int i=int(journal.size())-1;i>=0;--i) { // newest first
        const auto& entry=journal.at(i);
        if(!filter.isEmpty() && entry.kind!=filter)continue;
        const int r=m_table->rowCount();
        m_table->insertRow(r);
        QString line=entry.text;
        line.replace('\n',QStringLiteral("  ·  "));
        const QStringList cells{entry.at.toString("dd.MM HH:mm:ss"),kindTitle(entry.kind),line,entry.status};
        for(int c=0;c<cells.size();++c) {
            auto* item=new QTableWidgetItem(cells.at(c));
            if(c==2)item->setData(Qt::UserRole,entry.text);
            if(c==3 && !entry.status.isEmpty())item->setForeground(entry.status==QLatin1String("delivered")?Theme::ok:Theme::warning);
            m_table->setItem(r,c,item);
        }
    }
    showSelected();
}
void BotActivityPage::showSelected() {
    const auto rows=m_table->selectionModel()?m_table->selectionModel()->selectedRows(2):QModelIndexList();
    m_text->setPlainText(rows.isEmpty()?QString():rows.first().data(Qt::UserRole).toString());
}
}
