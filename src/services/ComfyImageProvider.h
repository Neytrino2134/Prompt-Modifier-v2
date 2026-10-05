#pragma once
#include "ComfyClient.h"
#include "ImageExecutionService.h"
#include <memory>
namespace Services {
// One endpoint/profile owns a journal and a resource group. No server launch here.
class ComfyImageProvider:public QObject {
    Q_OBJECT
public:
    explicit ComfyImageProvider(ComfyOptions options,QObject* parent=nullptr);
    void attach(ImageExecutionService& service,const QString& providerId,const QString& resourceGroup);
    bool resume(const QString& remoteId);
    ComfyClient& client(){return m_client;}
signals:
    void recoveryRequired(const QString& remoteId,const QString& reason);
private:
    struct Run {QString id;ImageExecutionService::ResultDone done;GenerationQueue::Cancel uploadCancel;bool cancelRequested{false},cancelSent{false},finished{false};};
    GenerationQueue::Cancel dispatch(const ImageRequest& request,ImageExecutionService::ResultDone done);
    void requestCancel(const std::shared_ptr<Run>& run);
    void complete(const std::shared_ptr<Run>& run,bool ok,const ImageResult& result,const QString& error);
    static bool snapshotOriginals(ImageRequest& request,QString& error);
    void uploadAndSubmit(const std::shared_ptr<Run>& run,QJsonObject graph,const QStringList& outputs,const ImageRequest& request);
    ComfyClient m_client;
    QHash<QString,std::shared_ptr<Run>> m_runs;
};
// Resolve and snapshot an endpoint before queue admission. Profiles never retarget live clients.
class ComfyProfileRegistry:public QObject {
public:
    ComfyProfileRegistry(ImageExecutionService& service,const QString& storageRoot,QObject* parent=nullptr);
    bool resolve(ImageRequest& request,QString& error);
private:
    ImageExecutionService& m_service;
    QString m_storageRoot;
    QHash<QString,std::shared_ptr<ComfyImageProvider>> m_profiles;
};
}
