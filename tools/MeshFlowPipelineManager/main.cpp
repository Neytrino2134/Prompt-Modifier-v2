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
#include <QFile>
#include <QSaveFile>
#include <QJsonDocument>
#include <QTimer>
#include <cstdio>

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    QApplication::setOrganizationName("MeshFlow");
    QApplication::setApplicationName("MeshFlowPipelineManager");
    QApplication::setApplicationVersion("0.1.0");
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/PipelineManager.ico")));
    // Explicit CLI calls use the same registry and workflow as Unreal Integration.
    // They do not activate or interrupt the resident GUI instance.
    const auto arguments = app.arguments();
    if(arguments.contains("--agent-request")) {
        const int index = arguments.indexOf("--agent-request");
        if(index+1 >= arguments.size())return 2;
        QFile request(arguments.at(index+1));
        if(!request.open(QIODevice::ReadOnly))return 2;
        const auto document = QJsonDocument::fromJson(request.readAll());
        if(!document.isObject())return 2;
        const auto input = document.object();
        const auto tool = input.value("tool").toString();
        const auto params = input.value("arguments").toObject();
        const auto root = input.value("authorized_pack_root").toString();
        const bool approved = input.value("approved").toBool();
        const auto output = input.value("result_path").toString();
        if(!tool.startsWith("unreal.") || root.isEmpty() || output.isEmpty())return 2;
        MeshFlow::ToolRegistry registry;
        MeshFlow::Unreal::registerTools(registry);
        MeshFlow::PathPolicy policy;
        policy.allow(root);
        const auto descriptor = registry.descriptor(tool);
        if(!descriptor || !policy.violation(*descriptor,params).isEmpty())return 2;
        if(descriptor->requiresConfirmation && !approved)return 2;
        MeshFlow::ToolDispatcher dispatcher(registry,policy);
        auto write = [output](const QJsonObject& value) {
            QSaveFile file(output);
            if(!file.open(QIODevice::WriteOnly))return false;
            file.write(QJsonDocument(value).toJson(QJsonDocument::Indented));
            return file.commit();
        };
        if(!write({{"state","queued"},{"tool",tool}}))return 2;
        QTimer::singleShot(0,&app,[&] {
            auto* call=dispatcher.invokeAsync(tool,params,MeshFlow::Caller::Ui);
            QObject::connect(call,&MeshFlow::ToolCall::progress,&app,[&](const MeshFlow::ToolProgress& progress) {
                write({{"state","running"},{"tool",tool},{"progress",progress.overall},{"current",progress.current}});
            });
            QObject::connect(call,&MeshFlow::ToolCall::logMessage,&app,[](MeshFlow::LogLevel level,const QString& message) {
                std::fprintf(stderr,"%s %s\n",MeshFlow::toString(level).toUtf8().constData(),message.toUtf8().constData());
                std::fflush(stderr);
            });
            QObject::connect(call,&MeshFlow::ToolCall::finished,&app,[&](const MeshFlow::ToolResult& result) {
                const bool saved=write({{"state",result.ok?"done":result.cancelled?"cancelled":"failed"},
                    {"tool",tool},{"ok",result.ok},{"error",result.error},{"data",result.data}});
                app.exit(saved && result.ok?0:1);
            });
        });
        return app.exec();
    }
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
