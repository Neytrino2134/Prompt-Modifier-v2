// MeshFlow Pipeline Manager v0.1 — standalone pipeline shell of the Prompt Modifier 2 ecosystem.
#include "core/AgentJobs.h"
#include "core/PlannedTools.h"
#include "core/ToolDispatcher.h"
#include "meshflow/MeshFlowIpc.h"
#include "modules/BlenderProcessing/BlenderTools.h"
#include "modules/Cleanup/CleanupTools.h"
#include "modules/MediaGallery/MediaGallery.h"
#include "modules/Motion/MotionBridge.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/Tripo/TripoTools.h"
#include "modules/UnrealIntegration/UnrealPipeline.h"
#include "modules/PackageBuilder/PackageBuilderTools.h"
#include "modules/Projects/ProjectStore.h"
#include "modules/Projects/ProductCatalog.h"
#include "modules/Projects/PackCreator.h"
#include "modules/Queue/QueueTools.h"
#include "ui/MainWindow.h"
#include "ui/MeshFlowTheme.h"
#include "ui/SettingsPage.h"
#include "ui/SingleInstance.h"
#include "ui/Widgets.h"
#include <QApplication>
#include <QIcon>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QTimer>
#include <QUuid>
#include <cstdio>

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    QApplication::setOrganizationName("MeshFlow");
    QApplication::setApplicationName("MeshFlowPipelineManager");
    QApplication::setApplicationVersion("0.1.0");
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/PipelineManager.ico")));
    // Agent control: --agent-request <request.json> runs one registered tool as Caller::Agent,
    // with no dialogs. A running MeshFlow executes it itself (the UI shows the call and its
    // log); otherwise this process runs it headless. See AGENTS.md.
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
        const auto output = input.value("result_path").toString();
        if(tool.isEmpty() || output.isEmpty())return 2;
        auto write = [output](const QJsonObject& value) {
            QSaveFile file(output);
            if(!file.open(QIODevice::WriteOnly))return false;
            file.write(QJsonDocument(value).toJson(QJsonDocument::Indented));
            return file.commit();
        };
        auto stderrLine = [](const QString& level,const QString& message) {
            std::fprintf(stderr,"%s %s\n",level.toUtf8().constData(),message.toUtf8().constData());
            std::fflush(stderr);
        };
        QJsonArray roots = input.value("granted_roots").toArray();
        if(input.value("authorized_pack_root").isString())roots.append(input.value("authorized_pack_root"));
        const QString jobId = input.value("job_id").toString(QUuid::createUuid().toString(QUuid::WithoutBraces));
        const QJsonObject payload{{"jobId",jobId},{"tool",tool},{"arguments",input.value("arguments").toObject()},
                                  {"approved",input.value("approved").toBool()},{"granted_roots",roots}};
        if(!write({{"state","queued"},{"tool",tool},{"jobId",jobId}}))return 2;
        auto isTerminal = [](const QString& state){return state==QLatin1String("done") || state==QLatin1String("failed") || state==QLatin1String("cancelled");};

        // 1) The resident MeshFlow runs the job: same core, visible in its UI.
        QLocalSocket socket;
        socket.connectToServer(MeshFlowIpc::serverName());
        if(socket.waitForConnected(500)) {
            socket.write(MeshFlowIpc::encode(MeshFlowIpc::TypeJobSubmit,payload));
            socket.flush();
            QString state;
            QObject::connect(&socket,&QLocalSocket::readyRead,&app,[&] {
                while(socket.canReadLine()) {
                    const auto message = MeshFlowIpc::decode(socket.readLine());
                    const auto body = message.value("payload").toObject();
                    if(message.value("type").toString()==QLatin1String("job.log")) {stderrLine(body.value("level").toString(),body.value("message").toString());continue;}
                    if(message.value("type").toString()!=MeshFlowIpc::TypeJobStatus || body.value("jobId").toString()!=jobId)continue;
                    state = body.value("state").toString();
                    write(body);
                    if(isTerminal(state)) {app.exit(body.value("ok").toBool()?0:1);return;}
                }
            });
            QObject::connect(&socket,&QLocalSocket::disconnected,&app,[&] {
                if(isTerminal(state))return;
                // The window went away mid-job: report what its job file says.
                QFile record(MeshFlow::AgentJobs::jobPath(jobId));
                if(record.open(QIODevice::ReadOnly)) {const auto last=QJsonDocument::fromJson(record.readAll()).object();write(last);app.exit(last.value("ok").toBool()?0:1);}
                else {write({{"state","failed"},{"tool",tool},{"jobId",jobId},{"ok",false},{"error","MeshFlow closed the agent channel before the job finished."}});app.exit(1);}
            });
            return app.exec();
        }

        // 2) No resident MeshFlow: run the same tools headless.
        MeshFlow::ToolRegistry registry;
        MeshFlow::Package::registerTools(registry);
        MeshFlow::Blender::registerTools(registry);
        MeshFlow::Media::registerTools(registry);
        MeshFlow::Motion::registerTools(registry);
        MeshFlow::Market::registerTools(registry);
        MeshFlow::Unreal::registerTools(registry);
        MeshFlow::Projects::registerTools(registry);
        MeshFlow::Projects::registerProductTools(registry);
        MeshFlow::Projects::registerPackTools(registry);
        MeshFlow::Cleanup::registerTools(registry);
        MeshFlow::Tripo::registerTools(registry);
        MeshFlow::Market::setBridgeLauncher([](const MeshFlow::Market::BridgeConfig& c,QString* e){return MeshFlow::Market::startBridgeProcess(c,true,e);});
        MeshFlow::PathPolicy policy;
        MeshFlow::ToolDispatcher dispatcher(registry,policy);
        dispatcher.setAgentAutoApprove(MeshFlow::Ui::SettingsPage::agentAutoApprove());
        MeshFlow::Projects::RunRecorder recorder(dispatcher);
        MeshFlow::AgentJobs jobs(dispatcher);
        QObject::connect(&jobs,&MeshFlow::AgentJobs::jobChanged,&app,[&](const QString& id,const QString&,const QString& state,const QString&) {
            if(id!=jobId || !isTerminal(state))return;
            QFile record(MeshFlow::AgentJobs::jobPath(jobId));
            const auto last = record.open(QIODevice::ReadOnly)?QJsonDocument::fromJson(record.readAll()).object():QJsonObject{};
            for(const auto& line:last.value("log").toArray())stderrLine(line.toObject().value("level").toString(),line.toObject().value("message").toString());
            QJsonObject status=last;status.remove("log");
            write(status);
            app.exit(status.value("ok").toBool()?0:1);
        });
        QTimer::singleShot(0,&app,[&]{jobs.submit(payload,nullptr);});
        return app.exec();
    }
    // Closing the window hides it to the tray; the app ends only through Exit (tray menu).
    QApplication::setQuitOnLastWindowClosed(false);

    MeshFlow::Ui::SingleInstance channel;
    bool listening=channel.listen();
    if(!listening && MeshFlow::Ui::SettingsPage::singleInstance() && MeshFlowIpc::sendToRunning(MeshFlowIpc::TypeActivate))
        return 0; // the running window comes to front

    MeshFlow::Ui::Theme::apply(app);
    MeshFlow::Ui::installWheelGuard(&app);

    // Tool layer shared by the UI and any future agent adapter.
    MeshFlow::ToolRegistry registry;
    MeshFlow::Package::registerTools(registry);
    MeshFlow::Blender::registerTools(registry);
    MeshFlow::Media::registerTools(registry);
    MeshFlow::Motion::registerTools(registry);
    MeshFlow::Market::registerTools(registry);
    MeshFlow::Unreal::registerTools(registry);
    MeshFlow::Projects::registerTools(registry);
    MeshFlow::Projects::registerProductTools(registry);
    MeshFlow::Projects::registerPackTools(registry);
    MeshFlow::Cleanup::registerTools(registry);
    MeshFlow::Tripo::registerTools(registry);
    MeshFlow::registerPlannedTools(registry);
    MeshFlow::PathPolicy policy;
    MeshFlow::ToolDispatcher dispatcher(registry,policy);
    dispatcher.setAgentAutoApprove(MeshFlow::Ui::SettingsPage::agentAutoApprove());
    // Stage times of the tools that leave no report of their own.
    // The FAB bridge starts by itself when a Marketplace tool finds none.
    MeshFlow::Market::setBridgeLauncher([](const MeshFlow::Market::BridgeConfig& c,QString* e){return MeshFlow::Market::startBridgeProcess(c,true,e);});
    MeshFlow::Projects::RunRecorder recorder(dispatcher);
    // Agent jobs arrive over the same local channel and run in this process.
    MeshFlow::AgentJobs jobs(dispatcher);

    MeshFlow::Ui::MainWindow window(dispatcher,listening);
    // The Task Queue lives in the window: its agent tools exist only here.
    MeshFlow::Queue::registerTools(registry,window.taskQueue());
    QObject::connect(&channel,&MeshFlow::Ui::SingleInstance::activateRequested,&window,&MeshFlow::Ui::MainWindow::bringToFront);
    QObject::connect(&channel,&MeshFlow::Ui::SingleInstance::messageReceived,&window,&MeshFlow::Ui::MainWindow::onChannelMessage);
    QObject::connect(&channel,&MeshFlow::Ui::SingleInstance::requestReceived,&jobs,[&jobs](const QJsonObject& message,QLocalSocket* socket){jobs.handle(message,socket);});
    QObject::connect(&jobs,&MeshFlow::AgentJobs::jobChanged,&window,&MeshFlow::Ui::MainWindow::onAgentJob);
    window.show();
    return app.exec();
}
