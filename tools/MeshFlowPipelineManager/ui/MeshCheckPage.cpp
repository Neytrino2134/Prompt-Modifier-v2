#include "MeshCheckPage.h"
#include <QApplication>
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
    m_log=new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(140);
    layout->addWidget(title);layout->addWidget(hint);layout->addLayout(row);layout->addWidget(m_table,1);layout->addWidget(m_log);
    connect(m_check,&QPushButton::clicked,this,&MeshCheckPage::check);
    connect(m_repair,&QPushButton::clicked,this,&MeshCheckPage::repair);
    m_timer.setInterval(3000);
    connect(&m_timer,&QTimer::timeout,this,&MeshCheckPage::poll);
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
    if(state=="failed")log(QStringLiteral("Stopped: ")+status.value("error").toString());
    else log(QStringLiteral("Done. Backups and reports: ")+status.value("directory").toString());
}
}
