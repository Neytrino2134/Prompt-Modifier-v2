// MeshFlow Pipeline Manager v0.1 — standalone pipeline shell of the Prompt Modifier 2 ecosystem.
#include "core/PlannedTools.h"
#include "core/ToolDispatcher.h"
#include "meshflow/MeshFlowIpc.h"
#include "modules/BlenderProcessing/BlenderTools.h"
#include "modules/MediaGallery/MediaGallery.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/UnrealIntegration/UnrealPipeline.h"
#include "modules/PackageBuilder/PackageBuilderTools.h"
#include "ui/MainWindow.h"
#include "ui/MeshFlowTheme.h"
#include "ui/SettingsPage.h"
#include "ui/SingleInstance.h"
#include <QApplication>
#include <QIcon>

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    QApplication::setOrganizationName("MeshFlow");
    QApplication::setApplicationName("MeshFlowPipelineManager");
    QApplication::setApplicationVersion("0.1.0");
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/PipelineManager.ico")));
    // Closing the window hides it to the tray; the app ends only through Exit (tray menu).
    QApplication::setQuitOnLastWindowClosed(false);

    MeshFlow::Ui::SingleInstance channel;
    bool listening=channel.listen();
    if(!listening && MeshFlow::Ui::SettingsPage::singleInstance() && MeshFlowIpc::sendToRunning(MeshFlowIpc::TypeActivate))
        return 0; // the running window comes to front

    MeshFlow::Ui::Theme::apply(app);

    // Tool layer shared by the UI and any future agent adapter.
    MeshFlow::ToolRegistry registry;
    MeshFlow::Package::registerTools(registry);
    MeshFlow::Blender::registerTools(registry);
    MeshFlow::Media::registerTools(registry);
    MeshFlow::Market::registerTools(registry);
    MeshFlow::Unreal::registerTools(registry);
    MeshFlow::registerPlannedTools(registry);
    MeshFlow::PathPolicy policy;
    MeshFlow::ToolDispatcher dispatcher(registry,policy);

    MeshFlow::Ui::MainWindow window(dispatcher,listening);
    QObject::connect(&channel,&MeshFlow::Ui::SingleInstance::activateRequested,&window,&MeshFlow::Ui::MainWindow::bringToFront);
    QObject::connect(&channel,&MeshFlow::Ui::SingleInstance::messageReceived,&window,&MeshFlow::Ui::MainWindow::onChannelMessage);
    window.show();
    return app.exec();
}
