#include "services/ComfyClient.h"
#include "services/ComfyWorkflow.h"
#include "services/ImageEditorPlan.h"
#include "services/ComfyImageProvider.h"
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QNetworkReply>
#include <QTextStream>
#include <QTimer>

using namespace Services;
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);app.setApplicationName("ComfyWorkflowRunner");
    QCommandLineParser parser;parser.setApplicationDescription("Native Comfy API workflow preflight and execution. Does not start or change the server.");parser.addHelpOption();
    parser.addOption({"workflow","API workflow file.","file"});
    parser.addOption({"endpoint","Existing Comfy server.","url","http://127.0.0.1:8188/"});
    parser.addOption({"output-node","Output node to retrieve (repeatable).","id"});
    parser.addOption({"output-dir","Private job journal and original-image directory.","directory"});
    parser.addOption({"run","Submit one execution after preflight; without this flag only checks are performed."});
    parser.addOption({"resume","Reattach an existing local job without resubmission.","job-id"});
    parser.addOption({"editor","Exercise the native AI Image Editor planner, uploader and shared queue (requires --run)."});
    parser.addOption({"image-a","Original image A (repeatable).","path"});
    parser.addOption({"image-b","Original image B (repeatable).","path"});
    parser.addOption({"mask","Original selection mask.","path"});
    parser.addOption({"image-bindings","JSON object of explicit a/b/mask loader bindings.","json","{}"});
    parser.addOption({"prompt","External node prompt; omitted to retain workflow's own prompt.","text"});
    parser.addOption({"prompt-node","Target node for external prompt.","id"});
    parser.addOption({"prompt-input","Target literal input for external prompt.","input","text"});
    parser.process(app);
    QTextStream out(stdout),err(stderr);
    if(parser.value("output-dir").isEmpty() || (parser.value("workflow").isEmpty() && !parser.isSet("resume"))) {err<<"Specify --output-dir and --workflow (or --resume).\n";return 2;}
    QJsonObject graph;QString error;
    if(!parser.isSet("resume")) {
        QFile file(parser.value("workflow"));
        if(!file.open(QIODevice::ReadOnly) || !ComfyWorkflow::parseApi(file.readAll(),&graph,&error)){err<<"Workflow rejected: "<<error<<"\n";return 2;}
    }
    if(parser.isSet("editor")) {
        if(!parser.isSet("run") || parser.isSet("resume")){err<<"Editor acceptance requires --run and cannot resubmit a resumed job.\n";return 2;}
        Canvas::NodeEntity node(1,Canvas::NodeKind::ImageEditor,"CLI Editor Acceptance",Canvas::Rect{0,0,400,400},DirectX::XMFLOAT4{0,0,0,1});
        node.setProperty("provider","comfy-local");node.setProperty("comfy_server_url",parser.value("endpoint").toStdString());
        node.setProperty("comfy_workflow_json",QJsonDocument(graph).toJson(QJsonDocument::Compact).toStdString());
        node.setProperty("comfy_output_nodes",parser.values("output-node").join(',').toStdString());
        node.setProperty("comfy_image_bindings",parser.value("image-bindings").toStdString());
        node.setProperty("comfy_use_workflow_prompt",parser.isSet("prompt")?"false":"true");
        node.setProperty("comfy_prompt_binding_node",parser.value("prompt-node").toStdString());
        node.setProperty("comfy_prompt_binding_input",parser.value("prompt-input").toStdString());
        node.setContentText(parser.value("prompt").toStdString());node.setProperty("editor_mask_path",parser.value("mask").toStdString());
        std::vector<std::string> a,b;for(const auto& path:parser.values("image-a"))a.push_back(path.toStdString());for(const auto& path:parser.values("image-b"))b.push_back(path.toStdString());
        node.setEditorInputImages(a);node.setEditorInputImagesB(b);
        const auto plan=ImageEditorPlan::build(node,{},"native-acceptance");
        if(!plan.error.isEmpty() || plan.frames.size()!=1){err<<"Editor plan rejected: "<<plan.error<<Qt::endl;return 2;}
        const auto root=QDir(parser.value("output-dir")).absolutePath();QDir().mkpath(root);
        GenerationQueue queue(root+"/queue.json");ImageExecutionService service(queue);ComfyProfileRegistry profiles(service,root);
        QObject::connect(&queue,&GenerationQueue::changed,&app,[&]{for(const auto& task:queue.tasks())out<<task.id<<" "<<GenerationQueue::stateName(task.state)<<Qt::endl;});
        service.submitResult(plan.frames.first().request,[&](bool ok,const ImageResult& result,const QString& message){
            out<<(ok?"EDITOR SUCCESS":"EDITOR FAILED")<<Qt::endl;for(const auto& path:result.paths)out<<path<<Qt::endl;
            if(!message.isEmpty())err<<message<<Qt::endl;app.exit(ok?0:3);
        });
        QTimer::singleShot(60*60*1000,&app,[&]{err<<"Timeout: server job journal retained; no automatic resubmission.\n";app.exit(4);});
        return app.exec();
    }
    ComfyOptions options;options.endpoint=QUrl(parser.value("endpoint"));options.outputDirectory=QDir(parser.value("output-dir")).absolutePath();
    options.journalPath=QDir(options.outputDirectory).filePath("jobs.json");ComfyClient client(options);
    QObject::connect(&client,&ComfyClient::jobChanged,&app,[&](const QString& id,const QString& state){out<<id<<" "<<state<<Qt::endl;});
    QObject::connect(&client,&ComfyClient::storageError,&app,[&](const QString& message){err<<message<<Qt::endl;});
    QObject::connect(&client,&ComfyClient::jobFinished,&app,[&](const QString& id,bool ok,const QStringList& paths,const QString& message){
        out<<id<<" "<<(ok?"SUCCESS":"INCOMPLETE")<<Qt::endl;for(const auto& path:paths)out<<path<<Qt::endl;
        if(!message.isEmpty())err<<message<<Qt::endl;app.exit(ok?0:3);
    });
    QNetworkAccessManager network;
    client.inspect([&](bool ok,const QJsonObject& stats,const QString& message){
        if(!ok){err<<message<<Qt::endl;app.exit(3);return;}
        out<<"Connected to ComfyUI "<<stats["system"].toObject()["comfyui_version"].toString()<<Qt::endl;
        if(parser.isSet("resume")){if(!client.resume(parser.value("resume"))){err<<"Job cannot be resumed.\n";app.exit(2);}return;}
        QNetworkRequest request(options.endpoint.resolved(QUrl("object_info")));request.setTransferTimeout(30000);
        auto* reply=network.get(request);
        QObject::connect(reply,&QNetworkReply::finished,&app,[&,reply]{
            const auto schema=QJsonDocument::fromJson(reply->readAll()).object();const auto networkError=reply->error();reply->deleteLater();
            if(networkError!=QNetworkReply::NoError || schema.isEmpty()){err<<"Cannot read runtime schema.\n";app.exit(3);return;}
            QStringList problems;
            for(auto it=graph.begin();it!=graph.end();++it) {
                auto node=it.value().toObject();const auto kind=node["class_type"].toString();
                if(!schema.contains(kind)){problems<<"Missing node class: "+kind;continue;}
                const auto inputSchema=schema[kind].toObject()["input"].toObject();
                auto fields=inputSchema["required"].toObject();const auto optional=inputSchema["optional"].toObject();
                for(auto f=optional.begin();f!=optional.end();++f)fields[f.key()]=f.value();
                auto inputs=node["inputs"].toObject();
                for(auto input=inputs.begin();input!=inputs.end();++input) {
                    const auto field=fields[input.key()].toArray();
                    if(!input.value().isString() || field.isEmpty() || !field[0].isArray())continue;
                    if(!field[0].toArray().contains(input.value()))problems<<"Unavailable value at "+it.key()+"."+input.key()+": "+input.value().toString();
                }
            }
            if(!problems.isEmpty()){for(const auto& problem:problems)err<<problem<<Qt::endl;app.exit(2);return;}
            out<<"Preflight passed: "<<graph.size()<<" API nodes; referenced models/images found in runtime schema."<<Qt::endl;
            if(!parser.isSet("run")){app.exit(0);return;}
            const auto outputs=parser.values("output-node");
            auto id=client.submit(graph,outputs,&error);if(id.isEmpty()){err<<error<<Qt::endl;app.exit(2);}
        });
    });
    // Bound live checks without interrupting foreign work or resubmitting on timeout.
    QTimer::singleShot(60*60*1000,&app,[&]{err<<"Timeout: journal retained; use --resume to reattach.\n";app.exit(4);});
    return app.exec();
}
