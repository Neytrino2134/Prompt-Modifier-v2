#pragma once
#include "ImageExecutionService.h"
#include "ImageGenerationMetadata.h"
#include "ModelCatalog.h"
#include "StoragePaths.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QHttpMultiPart>
#include <QMimeDatabase>
#include <QPointer>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QUuid>
#include <QSvgRenderer>
#include <QThreadPool>
#include <QCoreApplication>

namespace Services {
// Direct Images API transport. Queue admission captures original reference bytes.
class OpenAiImageProvider {
public:
    static bool snapshot(ImageRequest& r,QString& error) {
        r.model=Models::normalize(r.model);
        if(Models::provider(r.model)!="openai"){error="Select an OpenAI image model.";return false;}
        if(r.prompt.trimmed().isEmpty()){error="Image prompt cannot be empty.";return false;}
        if(!Models::ratios(r.model).contains(r.aspectRatio) || !Models::resolutions(r.model).contains(r.resolution)) {
            error="Unsupported aspect ratio or resolution for this OpenAI model.";return false;
        }
        if(!Models::qualities(r.model).contains(r.quality))r.quality="high";
        if(!QStringList{"png","jpeg","webp","svg"}.contains(r.outputFormat)){error="Unsupported OpenAI output format.";return false;}
        if(r.outputFormat=="svg" && !r.model.startsWith("gpt-image-2.6")){error="SVG output requires GPT Image 2.6.";return false;}
        if(r.outputFormat=="svg" && (!r.images.isEmpty() || !r.maskPath.isEmpty())){error="OpenAI SVG output supports text-only generation, not image edits or references.";return false;}
        if(r.images.size()>16){error="OpenAI accepts at most 16 reference images.";return false;}
        if(!r.maskPath.isEmpty()){error="This OpenAI image transport does not support selection masks.";return false;}
        for(const auto& path:r.images) {
            if(!r.originalInputs.contains(path)) {
                QFile file(path);
                if(!file.open(QIODevice::ReadOnly)){error="Cannot read reference image: "+path;return false;}
                const auto bytes=file.readAll();
                if(file.error()!=QFileDevice::NoError){error="Cannot read reference image: "+path;return false;}
                r.originalInputs.insert(path,bytes);
            }
            const auto& bytes=r.originalInputs[path];
            const auto mime=QMimeDatabase().mimeTypeForData(bytes).name();
            if(bytes.size()>50*1024*1024 || !QStringList{"image/png","image/jpeg","image/webp"}.contains(mime)) {
                error="OpenAI references must be PNG, JPEG or WebP, up to 50 MB: "+path;return false;
            }
        }
        r.providerOptions["size"]=Models::outputSize(r.aspectRatio,r.resolution);
        if(r.outputFormat=="svg") {
            auto author=r.providerOptions["svgModel"].toString().trimmed();
            if(author.isEmpty())author="gpt-6.1-sol";
            r.providerOptions["svgModel"]=author;
        }
        return true;
    }
    static GenerationQueue::Cancel dispatch(const ImageRequest& r,ImageExecutionService::ResultDone done) {
        const auto key=QSettings("PromptModifier2","PromptModifierApp").value("openai_api_key").toString().trimmed();
        if(key.isEmpty()){done(false,{},"Добавьте ключ OpenAI в настройках приложения.");return {};}
        static QNetworkAccessManager network;
        QNetworkRequest request(QUrl(r.images.isEmpty()?"https://api.openai.com/v1/images/generations":"https://api.openai.com/v1/images/edits"));
        request.setRawHeader("Authorization","Bearer "+key.toUtf8());request.setTransferTimeout(300000);
        QJsonObject fields{{"model",r.model},{"prompt",r.prompt},{"size",r.providerOptions["size"]},
                                 {"quality",r.quality},{"output_format",r.outputFormat}};
        if(r.model.startsWith("gpt-image-2.6")) {
            const auto complexity=r.providerOptions["complexity"].toString("high");
            fields["complexity"]=QStringList{"low","medium","high"}.contains(complexity)?complexity:QString("high");
        }
        QNetworkReply* reply;
        if(r.outputFormat=="svg") {
            fields["n"]=1;
            fields["svg"]=QJsonObject{{"model",r.providerOptions["svgModel"].toString()}};
        }
        if(r.images.isEmpty()) {
            request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
            reply=network.post(request,QJsonDocument(fields).toJson(QJsonDocument::Compact));
        } else {
            auto* body=new QHttpMultiPart(QHttpMultiPart::FormDataType);
            for(auto i=fields.begin();i!=fields.end();++i) {
                QHttpPart part;part.setHeader(QNetworkRequest::ContentDispositionHeader,"form-data; name=\""+i.key()+"\"");
                part.setBody(i.value().toString().toUtf8());body->append(part);
            }
            for(const auto& path:r.images) {
                const auto bytes=r.originalInputs.value(path);const auto mime=QMimeDatabase().mimeTypeForData(bytes).name();
                QHttpPart part;part.setHeader(QNetworkRequest::ContentDispositionHeader,"form-data; name=\"image[]\"; filename=\"reference."+QString(mime=="image/jpeg"?"jpg":mime=="image/webp"?"webp":"png")+"\"");
                part.setHeader(QNetworkRequest::ContentTypeHeader,mime);part.setBody(bytes);body->append(part);
            }
            reply=network.post(request,body);body->setParent(reply);
        }
        QObject::connect(reply,&QNetworkReply::finished,reply,[reply,r,done=std::move(done)] {
            const auto response=QJsonDocument::fromJson(reply->readAll()).object();
            const auto networkError=reply->error();const auto message=reply->errorString();reply->deleteLater();
            if(networkError!=QNetworkReply::NoError) {
                done(false,{},networkError==QNetworkReply::OperationCanceledError?"Cancelled":response["error"].toObject()["message"].toString(message));return;
            }
            const auto data=response["data"].toArray();
            if(data.isEmpty()){done(false,{},"OpenAI returned no image.");return;}
            const auto encoded=data[0].toObject()["b64_json"].toString();
            // Decoding, metadata embedding and the file write run on a worker; the callback returns on the GUI thread.
            QThreadPool::globalInstance()->start([encoded,r,done]{
                const auto finish=[done](bool ok,ImageResult result,QString error){
                    QMetaObject::invokeMethod(QCoreApplication::instance(),[done,ok,result,error]{done(ok,result,error);},Qt::QueuedConnection);
                };
                auto bytes=QByteArray::fromBase64(encoded.toLatin1());
                if(bytes.isEmpty()){finish(false,{},"OpenAI returned no image bytes.");return;}
                if(r.outputFormat=="svg" && !QSvgRenderer(bytes).isValid()){finish(false,{},"OpenAI returned invalid SVG data.");return;}
                if(!embedPngGenerationMetadata(bytes,r.recipe())){finish(false,{},"Cannot embed PNG generation metadata.");return;}
                const auto directory=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/Outputs";
                if(!QDir().mkpath(directory)){finish(false,{},"Cannot create image output folder.");return;}
                const auto path=directory+"/image_"+QUuid::createUuid().toString(QUuid::WithoutBraces)+"."+r.outputFormat;
                QSaveFile file(path);
                if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
                    finish(false,{},"Cannot save OpenAI image: "+file.errorString());return;
                }
                if(r.autoSave)StoragePaths::copyFile(path,StoragePaths::Category::Images,nullptr,"Image");
                ImageResult result;result.paths<<path;finish(true,result,{});
            });
        });
        const QPointer<QNetworkReply> guard(reply);
        return [guard]{if(guard && !guard->isFinished())guard->abort();};
    }
};
}
