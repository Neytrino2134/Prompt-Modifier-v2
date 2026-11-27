#include "StatisticsPage.h"
#include "ProductsPanel.h"
#include "BarChart.h"
#include "Widgets.h"
#include "core/ToolDispatcher.h"
#include "modules/Projects/PackInspector.h"
#include "modules/Projects/ProjectStore.h"
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
const QStringList kTimed={"blender","zbrush","unreal","uefn","package","draft"};
bool counted(const QJsonObject& pack) {return !pack.value("excluded").toBool() && !pack.value("missing").toBool();}
QString timeOf(const QJsonObject& pack,const QString& stage) {
    const auto seconds=pack.value("stages").toObject().value(stage).toObject().value("seconds");
    return seconds.isDouble()?Projects::durationText(seconds.toDouble()):QStringLiteral("—");
}
}

StatisticsPage::StatisticsPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("document","Statistics","Packs, unique assets, measured production time and publication states."));
    auto* body=new QWidget(this);
    auto* column=new QVBoxLayout(body);
    column->setContentsMargins(18,16,18,16);
    column->setSpacing(12);

    auto* cards=new QGridLayout;
    cards->setSpacing(10);
    const QList<QPair<QString,QString>> figures={{"packs","Packs"},{"assets","Unique assets"},{"published","Published assets"},
                                                 {"review","In review assets"},{"time","Machine time"},{"per_asset","Time per asset"}};
    for(int i=0;i<figures.size();++i) {
        auto* card=makeCard(body);
        auto* inner=new QVBoxLayout(card);
        inner->setContentsMargins(14,10,14,10);
        auto* value=new QLabel(QStringLiteral("—"),card);
        value->setObjectName("statValue");
        inner->addWidget(value);
        inner->addWidget(makeMutedLabel(figures.at(i).second,card));
        m_cards.insert(figures.at(i).first,value);
        cards->addWidget(card,i/3,i%3);
    }
    column->addLayout(cards);
    m_note=makeMutedLabel({},body);
    column->addWidget(m_note);

    const auto chart=[body](const QString& title,BarChart** out) {
        auto* box=new QGroupBox(title,body);
        auto* inner=new QVBoxLayout(box);
        *out=new BarChart(box);
        inner->addWidget(*out);
        inner->addStretch(1);
        return box;
    };
    auto* charts=new QGridLayout;
    charts->setSpacing(12);
    charts->addWidget(chart("Machine time by stage",&m_stages),0,0);
    charts->addWidget(chart("Time per asset by pack",&m_perAsset),0,1);
    charts->addWidget(chart("Unique assets by production month",&m_months),1,0);
    charts->addWidget(chart("Packs by publication state",&m_publication),1,1);
    charts->setColumnStretch(0,1);
    charts->setColumnStretch(1,1);
    column->addLayout(charts);

    auto* box=new QGroupBox("Packs",body);
    auto* inner=new QVBoxLayout(box);
    QStringList headers{"Pack","Assets"};
    for(const auto& id:kTimed)headers<<Projects::stageTitle(id);
    headers<<"Total"<<"Per asset"<<"Started"<<"Submitted"<<"Published"<<"Publication";
    m_table=new QTableWidget(0,int(headers.size()),box);
    m_table->setHorizontalHeaderLabels(headers);
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    inner->addWidget(m_table);
    auto* actions=new QHBoxLayout;
    m_refresh=new QPushButton("Refresh",box);
    auto* save=new QPushButton("Export CSV…",box);
    for(auto* b:{m_refresh,save}) {b->setCursor(Qt::PointingHandCursor);b->setAutoDefault(false);actions->addWidget(b);}
    actions->addStretch(1);
    inner->addLayout(actions);
    column->addWidget(box);
    column->addStretch(1);
    // The figures and the store links of the products.
    auto* tabs=new QTabWidget(this);
    tabs->addTab(body,"Production");
    tabs->addTab(new ProductsPanel(dispatcher,tabs),"Products");
    auto* frame=new QVBoxLayout;
    frame->setContentsMargins(18,10,18,0);
    frame->addWidget(tabs);
    layout->addLayout(frame,1);

    connect(m_refresh,&QPushButton::clicked,this,[this]{
        m_refresh->setEnabled(false);
        auto* call=m_dispatcher.invokeAsync("projects.scan",{},Caller::Ui);
        connect(call,&ToolCall::finished,this,[this](const ToolResult& result){
            m_refresh->setEnabled(true);
            if(!result.ok)m_note->setText(result.error);
        });
    });
    connect(save,&QPushButton::clicked,this,&StatisticsPage::exportCsv);
    connect(&m_dispatcher,&ToolDispatcher::callFinished,this,[this](const QString& tool,const ToolResult& result){
        if(result.ok && (tool==QLatin1String("projects.scan") || tool==QLatin1String("projects.set_state") || tool==QLatin1String("service.delete_pack") || tool==QLatin1String("service.restore_pack")))reload();
    });
    reload();
}

void StatisticsPage::showEvent(QShowEvent* event) {QWidget::showEvent(event);reload();}

void StatisticsPage::reload() {
    const Projects::ProjectStore store;
    m_packs=store.packs();
    const auto stats=Projects::statistics(m_packs);
    m_cards["packs"]->setText(QString::number(stats.value("packs").toInt()));
    m_cards["assets"]->setText(QString::number(stats.value("assets").toInt()));
    QList<BarChart::Bar> publication;
    for(const auto& value:stats.value("publication").toArray()) {
        const auto s=value.toObject();
        const QString status=s.value("status").toString();
        if(status==QLatin1String("published"))m_cards["published"]->setText(QString::number(s.value("assets").toInt()));
        if(status==QLatin1String("in_review"))m_cards["review"]->setText(QString::number(s.value("assets").toInt()));
        publication<<BarChart::Bar{s.value("title").toString(),double(s.value("packs").toInt()),
                                   QStringLiteral("%1 pack(s) · %2 assets").arg(s.value("packs").toInt()).arg(s.value("assets").toInt())};
    }
    m_publication->setBars(publication,"No packs");
    m_cards["time"]->setText(Projects::durationText(stats.value("machine_seconds").toDouble()));
    const auto perAsset=stats.value("seconds_per_asset");
    m_cards["per_asset"]->setText(perAsset.isDouble()?Projects::durationText(perAsset.toDouble()):QStringLiteral("—"));
    m_note->setText(QStringLiteral("Only measured time is counted (tool reports and MeshFlow timers); manual Photoshop work is not. "
                                   "Time per asset uses the %1 pack(s) whose Blender stage has timing reports (%2 assets). Scanned %3.")
                        .arg(stats.value("timed_packs").toInt()).arg(stats.value("timed_assets").toInt()).arg(store.updatedAt().replace('T',' ')));

    QList<BarChart::Bar> stages,months,packs;
    for(const auto& value:stats.value("stages").toArray()) {
        const auto s=value.toObject();
        if(!s.value("measured_packs").toInt())continue;
        stages<<BarChart::Bar{s.value("title").toString(),s.value("seconds").toDouble(),
                              QStringLiteral("%1 · %2 pack(s)").arg(Projects::durationText(s.value("seconds").toDouble())).arg(s.value("measured_packs").toInt())};
    }
    m_stages->setBars(stages,"No measured time yet");
    for(const auto& value:stats.value("months").toArray()) {
        const auto m=value.toObject();
        months<<BarChart::Bar{m.value("month").toString(),double(m.value("assets").toInt()),QString::number(m.value("assets").toInt())};
    }
    m_months->setBars(months,"No assets yet");

    m_table->setRowCount(0);
    for(const auto& value:std::as_const(m_packs)) {
        const auto pack=value.toObject();
        if(!counted(pack))continue;
        const int assets=pack.value("assets").toInt();
        const double total=pack.value("machine_seconds").toDouble();
        const bool timed=assets>0 && pack.value("stages").toObject().value("blender").toObject().value("seconds").isDouble();
        if(timed)packs<<BarChart::Bar{pack.value("pack").toString(),total/assets,Projects::durationText(total/assets)};
        const int r=m_table->rowCount();
        m_table->insertRow(r);
        int c=0;
        const auto cell=[this,r,&c](const QString& text){m_table->setItem(r,c++,new QTableWidgetItem(text));};
        cell(pack.value("pack").toString());
        cell(assets?QString::number(assets):QStringLiteral("—"));
        for(const auto& id:kTimed)cell(timeOf(pack,id));
        cell(total>0?Projects::durationText(total):QStringLiteral("—"));
        cell(timed?Projects::durationText(total/assets):QStringLiteral("—"));
        const auto p=pack.value("publication").toObject();
        cell(pack.value("first_activity").toString().left(10));
        cell(p.value("submitted_at").toString().left(10));
        cell(p.value("published_at").toString().left(10));
        cell(Projects::publicationTitle(p.value("status").toString()));
    }
    m_perAsset->setBars(packs,"No pack with Blender timing reports yet");
    m_table->setFixedHeight(qMax(120,m_table->horizontalHeader()->sizeHint().height()+m_table->rowCount()*34+20));
}

QString StatisticsPage::csv() const {
    const auto quote=[](QString text){return '"'+text.replace('"',QLatin1String("\"\""))+'"';};
    QStringList header{"pack","unique_assets","meshes"};
    for(const auto& id:Projects::stageIds())header<<id+"_seconds"<<id+"_state";
    header<<"machine_seconds"<<"first_activity"<<"last_activity"<<"submitted_at"<<"published_at"<<"publication"<<"counted";
    QStringList lines{header.join(',')};
    for(const auto& value:m_packs) {
        const auto pack=value.toObject();
        QStringList row{quote(pack.value("pack").toString()),QString::number(pack.value("assets").toInt()),QString::number(pack.value("meshes").toInt())};
        for(const auto& id:Projects::stageIds()) {
            const auto stage=pack.value("stages").toObject().value(id).toObject();
            const auto seconds=stage.value("seconds");
            row<<(seconds.isDouble()?QString::number(seconds.toDouble(),'f',1):QString())<<stage.value("state").toString();
        }
        const auto p=pack.value("publication").toObject();
        row<<QString::number(pack.value("machine_seconds").toDouble(),'f',1)<<pack.value("first_activity").toString()<<pack.value("last_activity").toString()
           <<p.value("submitted_at").toString()<<p.value("published_at").toString()<<p.value("status").toString()<<(counted(pack)?"yes":"no");
        lines<<row.join(',');
    }
    return lines.join("\r\n")+"\r\n";
}

void StatisticsPage::exportCsv() {
    const QString path=QFileDialog::getSaveFileName(this,"Export statistics",QDir::home().filePath("meshflow_statistics.csv"),"CSV (*.csv)");
    if(path.isEmpty())return;
    QSaveFile file(path);
    // The byte order mark lets Excel read the pack names as UTF-8.
    if(!file.open(QIODevice::WriteOnly) || file.write("\xEF\xBB\xBF"+csv().toUtf8())<0 || !file.commit())
        QMessageBox::warning(this,"Statistics",QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(path)));
}
}
