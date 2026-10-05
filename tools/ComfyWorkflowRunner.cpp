#include "services/ComfyClient.h"
#include "services/ComfyWorkflow.h"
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
    parser.process(app);
    QTextStream out(stdout),err(stderr);
    if(parser.value("output-dir").isEmpty() || (parser.value("workflow").isEmpty() && !parser.isSet("resume"))) {err<<"Specify --output-dir and --workflow (or --resume).\n";return 2;}
    QJsonObject graph;QString error;
    if(!parser.isSet("resume")) {
        QFile file(parser.value("workflow"));
        if(!file.open(QIODevice::ReadOnly) || !ComfyWorkflow::parseApi(file.readAll(),&graph,&error)){err<<"Workflow rejected: "<<error<<"\n";return 2;}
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
