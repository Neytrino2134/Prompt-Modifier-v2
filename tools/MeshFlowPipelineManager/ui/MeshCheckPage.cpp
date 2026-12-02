#include "MeshCheckPage.h"
#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QPixmap>
#include <QSplitter>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QString scoreText(const QJsonValue& summary) {return QString::number(summary.toObject().value("score").toDouble(),'f',2);}
}

MeshCheckPage::MeshCheckPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    auto* title=new QLabel(QStringLiteral("Mesh Check"),this);
    title->setStyleSheet("font-size:20px;font-weight:600");
    auto* hint=new QLabel(QStringLiteral("Works on the _MID meshes of the open Blender project (the worker must use the add-on's scripts/agent/scripts/manifest.json). "
                                         "Score 0 = clean; meshes below 5 are skipped. A repair keeps backups in MeshCheck/<run>/before and reverts a mesh that does not improve."),this);
    hint->setWordWrap(true);
    auto* row=new QHBoxLayout;
    m_check=new QPushButton(QStringLiteral("Check meshes"),this);
    m_repair=new QPushButton(QStringLiteral("Repair flawed meshes"),this);
    m_status=new QLabel(QStringLiteral("Idle"),this);
    row->addWidget(m_check);row->addWidget(m_repair);row->addWidget(m_status,1);
    m_table=new QTableWidget(0,5,this);
    m_table->setHorizontalHeaderLabels({"Mesh","Faces","Score","Crossing","Result"});
    m_table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_before=new QLabel(this);
    m_current=new QLabel(this);
    m_density=new QLabel(this);
    m_stats=new QLabel(this);
    m_stats->setWordWrap(true);
    for(auto* label:{m_before,m_current,m_density}) {
        label->setAlignment(Qt::AlignCenter);
        label->setMinimumSize(240,240);
        label->setFrameShape(QFrame::StyledPanel);
    }
    auto* previews=new QWidget(this);
    auto* previewLayout=new QGridLayout(previews);
    previewLayout->addWidget(new QLabel(QStringLiteral("Before the last repair"),previews),0,0);
    previewLayout->addWidget(new QLabel(QStringLiteral("Current UV stretch (Area)"),previews),0,1);
    previewLayout->addWidget(new QLabel(QStringLiteral("Mesh density (blue typical, red dense)"),previews),0,2);
    previewLayout->addWidget(m_before,1,0);previewLayout->addWidget(m_current,1,1);previewLayout->addWidget(m_density,1,2);
    previewLayout->addWidget(m_stats,2,0,1,3);
    previewLayout->setRowStretch(1,1);
    auto* split=new QSplitter(Qt::Horizontal,this);
    split->addWidget(m_table);split->addWidget(previews);
    split->setStretchFactor(0,1);split->setStretchFactor(1,2);
    m_log=new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(140);
    layout->addWidget(title);layout->addWidget(hint);layout->addLayout(row);layout->addWidget(split,1);layout->addWidget(m_log);
    connect(m_table,&QTableWidget::itemSelectionChanged,this,&MeshCheckPage::showPreview);
    connect(m_check,&QPushButton::clicked,this,&MeshCheckPage::check);
    connect(m_repair,&QPushButton::clicked,this,&MeshCheckPage::repair);
    m_timer.setInterval(3000);
    connect(&m_timer,&QTimer::timeout,this,&MeshCheckPage::poll);
}

void MeshCheckPage::followPackageBuilder(const QString& packRoot) {
    if(packRoot==m_pack)return;
    m_pack=packRoot;
    if(!m_running)loadUvList();
}

// <pack>/UVCheck/<any>/<mesh>_<suffix>
QString MeshCheckPage::uvFile(const QString& mesh,const QString& suffix) const {
    if(m_pack.isEmpty())return {};
    QDirIterator it(m_pack+QStringLiteral("/UVCheck"),{mesh+'_'+suffix},QDir::Files,QDirIterator::Subdirectories);
    return it.hasNext()?it.next():QString();
}

// The newest MeshCheck run that backed this mesh up.
QString MeshCheckPage::beforeFile(const QString& mesh,const QString& suffix) const {
    if(m_pack.isEmpty())return {};
    const QDir runs(m_pack+QStringLiteral("/MeshCheck"));
    for(const auto& run:runs.entryList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name|QDir::Reversed)) {
        const QString file=runs.filePath(run+QStringLiteral("/before/")+mesh+'_'+suffix);
        if(QFileInfo::exists(file))return file;
    }
    return {};
}

void MeshCheckPage::loadUvList() {
    m_table->setRowCount(0);
    if(m_pack.isEmpty())return;
    QStringList meshes;
    QDirIterator it(m_pack+QStringLiteral("/UVCheck"),{"*_UVCheck.json"},QDir::Files,QDirIterator::Subdirectories);
    while(it.hasNext())meshes<<QFileInfo(it.next()).fileName().chopped(int(QStringLiteral("_UVCheck.json").size()));
    meshes.sort();
    m_table->setRowCount(int(meshes.size()));
    for(int i=0;i<meshes.size();++i) {
        QJsonObject report;
        QFile f(uvFile(meshes.at(i),QStringLiteral("UVCheck.json")));
        if(f.open(QIODevice::ReadOnly))report=QJsonDocument::fromJson(f.readAll()).object();
        m_table->setItem(i,0,new QTableWidgetItem(meshes.at(i)));
        m_table->setItem(i,1,new QTableWidgetItem(QString::number(report.value("polygon_count").toInt())));
        m_table->setItem(i,2,new QTableWidgetItem(QStringLiteral("UV only")));
        m_table->setItem(i,3,new QTableWidgetItem(QString::number(report.value("overlaps").toObject().value("pair_count").toInt())));
        m_table->setItem(i,4,new QTableWidgetItem(QStringLiteral("%1 UV candidates").arg(report.value("candidate_polygon_count").toInt())));
    }
    m_status->setText(QStringLiteral("%1 meshes with a UV Check report").arg(meshes.size()));
}

void MeshCheckPage::showPreview() {
    const auto rows=m_table->selectionModel()->selectedRows();
    if(rows.isEmpty())return;
    const QString mesh=m_table->item(rows.first().row(),0)->text();
    const auto show=[](QLabel* label,const QString& file,const QString& missing) {
        QPixmap pixmap(file);
        if(pixmap.isNull()) {label->setPixmap({});label->setText(missing);return;}
        label->setPixmap(pixmap.scaled(label->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));
    };
    const QString image=QStringLiteral("UV_Stretch_Area.png");
    show(m_before,beforeFile(mesh,image),QStringLiteral("No backup: the mesh was not repaired yet"));
    show(m_current,uvFile(mesh,image),QStringLiteral("No UV Check render. Run ReBake with UV Check Renders."));
    show(m_density,uvFile(mesh,QStringLiteral("UV_Density.png")),QStringLiteral("No density map yet. Run ReBake or Export UV Check."));
    const auto stats=[&](const QString& file) {
        QFile f(file);
        if(!f.open(QIODevice::ReadOnly))return QStringLiteral("-");
        const auto r=QJsonDocument::fromJson(f.readAll()).object();
        const auto angle=r.value("stretch").toObject().value("angle_degrees").toObject();
        return QStringLiteral("%1 faces · %2 UV candidates · p95 %3° · max %4° · %5 overlaps")
            .arg(r.value("polygon_count").toInt()).arg(r.value("candidate_polygon_count").toInt())
            .arg(angle.value("p95").toDouble(),0,'f',1).arg(angle.value("max").toDouble(),0,'f',0)
            .arg(r.value("overlaps").toObject().value("pair_count").toInt())
            +(r.contains("density")?QStringLiteral(" · density: %1 candidates in %2 regions, max x%3")
                .arg(r.value("density").toObject().value("candidate_polygon_count").toInt())
                .arg(r.value("density").toObject().value("region_count").toInt())
                .arg(r.value("density").toObject().value("density_ratio").toObject().value("max").toDouble(),0,'f',0):QString());
    };
    m_stats->setText(QStringLiteral("Before: %1\nCurrent: %2").arg(stats(beforeFile(mesh,QStringLiteral("UVCheck.json"))),stats(uvFile(mesh,QStringLiteral("UVCheck.json")))));
}

void MeshCheckPage::log(const QString& text) {m_log->appendPlainText(text);}

void MeshCheckPage::check() {
    m_status->setText(QStringLiteral("Checking…"));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto result=m_dispatcher.invokeSync("meshcheck.check",{},Caller::Ui);
    QApplication::restoreOverrideCursor();
    if(!result.ok) {m_status->setText(QStringLiteral("Failed"));log(result.error);return;}
    const auto rows=result.data.value("result").toObject().value("script_result").toArray();
    m_table->setRowCount(int(rows.size()));
    for(int i=0;i<rows.size();++i) {
        const auto row=rows.at(i).toObject();
        const auto summary=row.value("summary").toObject();
        m_table->setItem(i,0,new QTableWidgetItem(row.value("mesh").toString()));
        m_table->setItem(i,1,new QTableWidgetItem(QString::number(summary.value("faces").toInt())));
        m_table->setItem(i,2,new QTableWidgetItem(scoreText(summary)));
        m_table->setItem(i,3,new QTableWidgetItem(QString::number(summary.value("intersecting_pairs").toInt())));
        m_table->setItem(i,4,new QTableWidgetItem(summary.value("score").toDouble()>=5?"flawed":"ok"));
    }
    m_status->setText(QStringLiteral("%1 meshes checked").arg(rows.size()));
}

void MeshCheckPage::repair() {
    if(QMessageBox::question(this,"Mesh Check","Rebuild every mesh with a score of 5 or more? Backups are written to MeshCheck/<run>/before, "
                             "the live scene changes and ReBake re-exports FBX/GLB.")!=QMessageBox::Yes)return;
    CallOptions options;
    options.approved=true;
    const auto result=m_dispatcher.invokeSync("meshcheck.repair",{},Caller::Ui,nullptr,options);
    if(!result.ok) {m_status->setText(QStringLiteral("Failed"));log(result.error);return;}
    log(QStringLiteral("Repair started: ")+result.data.value("result").toObject().value("script_result").toObject().value("directory").toString());
    m_running=true;
    m_repair->setEnabled(false);m_check->setEnabled(false);
    m_timer.start();
}

void MeshCheckPage::poll() {
    const auto result=m_dispatcher.invokeSync("meshcheck.status",{},Caller::Ui);
    if(!result.ok) {log(result.error);return;}
    const auto status=result.data.value("result").toObject().value("script_result").toObject();
    const QString state=status.value("state").toString();
    m_status->setText(QStringLiteral("%1 · %2 · %3").arg(state,status.value("step").toString(),status.value("mesh").toString()));
    if(state=="running")return;
    m_timer.stop();
    m_running=false;
    m_repair->setEnabled(true);m_check->setEnabled(true);
    const auto results=status.value("results").toArray();
    m_table->setRowCount(int(results.size()));
    for(int i=0;i<results.size();++i) {
        const auto row=results.at(i).toObject();
        m_table->setItem(i,0,new QTableWidgetItem(row.value("mesh").toString()));
        m_table->setItem(i,1,new QTableWidgetItem(QStringLiteral("%1 → %2").arg(row.value("before").toObject().value("faces").toInt()).arg(row.value("faces_after").toInt())));
        m_table->setItem(i,2,new QTableWidgetItem(scoreText(row.value("before"))+QStringLiteral(" → ")+(row.contains("after")?scoreText(row.value("after")):QStringLiteral("-"))));
        m_table->setItem(i,3,new QTableWidgetItem(QString::number(row.value("after").toObject().value("intersecting_pairs").toInt())));
        m_table->setItem(i,4,new QTableWidgetItem(row.value("outcome").toString()+(row.contains("reason")?QStringLiteral(": ")+row.value("reason").toString():QString())));
    }
    if(m_table->currentRow()>=0)showPreview();
    if(state=="failed")log(QStringLiteral("Stopped: ")+status.value("error").toString());
    else log(QStringLiteral("Done. Backups and reports: ")+status.value("directory").toString());
}
}
