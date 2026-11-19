#include "SettingsPage.h"
#include "Widgets.h"
#include "meshflow/MeshFlowIpc.h"
#include <QCheckBox>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
bool SettingsPage::singleInstance() {return QSettings().value("app/single_instance",true).toBool();}
qint64 SettingsPage::largeArchiveBytes() {return qint64(QSettings().value("package/large_archive_mb",4096).toInt())*1024*1024;}

SettingsPage::SettingsPage(QWidget* parent):QWidget(parent) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("gear","Settings","MeshFlow application settings. Package Builder options live on its own page and are remembered there."));
    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(18,16,18,16);
    bodyLayout->setSpacing(12);

    auto* app=new QGroupBox("Application",body);
    auto* appForm=new QFormLayout(app);
    auto* single=new QCheckBox("Bring the running window to front instead of starting a second copy",app);
    single->setChecked(singleInstance());
    connect(single,&QCheckBox::toggled,this,[](bool on){QSettings().setValue("app/single_instance",on);});
    appForm->addRow(single);
    auto* reset=new QPushButton("Reset Window Layout",app);
    connect(reset,&QPushButton::clicked,this,&SettingsPage::resetLayoutRequested);
    appForm->addRow(reset);
    bodyLayout->addWidget(app);

    auto* packages=new QGroupBox("Package Builder",body);
    auto* packageForm=new QFormLayout(packages);
    auto* large=new QSpinBox(packages);
    large->setRange(1,1024*1024);
    large->setSuffix(" MB");
    large->setValue(QSettings().value("package/large_archive_mb",4096).toInt());
    connect(large,&QSpinBox::valueChanged,this,[this](int mb){QSettings().setValue("package/large_archive_mb",mb);emit largeArchiveLimitChanged();});
    packageForm->addRow("Warn about archives larger than",large);
    bodyLayout->addWidget(packages);

    auto* integration=new QGroupBox("Prompt Modifier 2",body);
    auto* integrationLayout=new QVBoxLayout(integration);
    integrationLayout->addWidget(makeMutedLabel(QStringLiteral(
        "PM2 starts MeshFlow from Tools → MeshFlow Pipeline Manager; the path to this executable is set in PM2 under the same menu. "
        "MeshFlow listens on the local channel \"%1\" for JSON messages (see src/meshflow/MeshFlowIpc.h). "
        "v0.1 only handles \"activate\"; project and concept messages are logged but not processed yet.").arg(MeshFlowIpc::serverName()),integration));
    integrationLayout->addWidget(makeMutedLabel(QStringLiteral("Settings file: %1").arg(QDir::toNativeSeparators(QSettings().fileName())),integration));
    bodyLayout->addWidget(integration);
    bodyLayout->addStretch(1);
    layout->addWidget(body,1);
}
}
