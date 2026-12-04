#include "NotificationEvents.h"
#include "Batch3DExecutionService.h"
#include "TripoClient.h"
#include "TripoProvider.h"
#include <QFile>
#include <QSaveFile>
#include <QBuffer>
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDataStream>
#include <limits>
#include <array>
#include <QSet>
#include <QImage>
#include <QRegularExpression>
#include <QStandardPaths>

namespace Services {

Batch3DExecutionService& Batch3DExecutionService::instance() {
    static Batch3DExecutionService service;return service;
}
Batch3DExecutionService::Batch3DExecutionService(TripoClient& client,QObject* parent):QObject(parent),m_ownTripo(std::make_unique<TripoProvider>(client)) {init();}
Batch3DExecutionService::Batch3DExecutionService(QObject* parent):QObject(parent) {init();}
ThreeDProvider& Batch3DExecutionService::provider(const QString& id)const{
    if(m_ownTripo)return *m_ownTripo;
    return ThreeDProviders::get(id);
}
void Batch3DExecutionService::init(){
    m_provider=&provider(ThreeDProviders::kDefault);
    const auto onSubmitted=[this](const QString& local,const QString& remote){
        if(!m_isRunning)return;
        for(auto it=m_activeTasks.cbegin();it!=m_activeTasks.cend();++it)if(it.value()==local){
            for(auto& p:m_state.packs)if(p.id==it.key()){p.taskId=remote;p.status="running";}publish();if(m_checkpointFailed)cancelBatch();break;
        }
    };
    if(m_ownTripo)connect(m_ownTripo.get(),&ThreeDProvider::taskSubmitted,this,onSubmitted);
    else for(const auto& id:ThreeDProviders::ids())connect(&ThreeDProviders::get(id),&ThreeDProvider::taskSubmitted,this,onSubmitted);
}
Batch3DExecutionService::~Batch3DExecutionService(){++m_epoch;m_isRunning=false;const auto tasks=m_activeTasks;m_activeTasks.clear();for(const auto& id:tasks)m_provider->cancelTask(id);}
static QString checkpointPath(const QString& id){
    if(!QRegularExpression("^[a-zA-Z0-9-]{1,80}$").match(id).hasMatch())return {};
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/batch3d-jobs/"+id+".json";
}
bool Batch3DExecutionService::loadCheckpoint(const QString& id,Core::Batch::BatchPrepareNodeState* state,QString* error)const{
    QFile file(checkpointPath(id));if(!state || !file.open(QIODevice::ReadOnly)){if(error)*error="Batch checkpoint unavailable";return false;}
    const auto doc=QJsonDocument::fromJson(file.readAll());const auto root=doc.object();
    if(root["version"].toInt()!=1 || !root["state"].isObject()){if(error)*error="Invalid batch checkpoint";return false;}
    // Old checkpoints have no "provider": they were Tripo batches.
    const auto& owner=provider(root["provider"].toString(ThreeDProviders::kDefault));
    if(root["serverUrl"].toString()!=owner.endpoint()){if(error)*error="Restore the original "+owner.displayName()+" endpoint (region) before recovering this batch";return false;}
    *state=Core::Batch::BatchPrepareNodeState::fromJson(root["state"].toObject());state->isBatchRunning=false;
    for(auto& p:state->packs)if(p.status=="running" || p.status=="uploading")p.status="interrupted";
    return true;
}
void Batch3DExecutionService::publish(){
    m_state.isBatchRunning=m_isRunning;m_state.batchProgressCompleted=m_completedCount+m_failedCount;
    m_state.batchProgressTotal=m_totalCount;m_state.batchProgressPercent=m_totalCount?100*(m_completedCount+m_failedCount)/m_totalCount:0;
    m_checkpointFailed=false;
    if(!m_checkpointId.isEmpty()){
        const auto path=checkpointPath(m_checkpointId);QDir().mkpath(QFileInfo(path).absolutePath());QSaveFile file(path);
        const auto data=QJsonDocument(QJsonObject{{"version",1},{"provider",m_provider->id()},{"serverUrl",m_provider->endpoint()},{"state",m_state.toJson()}}).toJson(QJsonDocument::Compact);
        if(!file.open(QIODevice::WriteOnly) || file.write(data)!=data.size() || !file.commit()){
            m_checkpointFailed=true;
            // Retain remote IDs in memory and report failure; never retry a paid submission.
            for(auto& p:m_state.packs)if(m_activeTasks.contains(p.id))p.error="Could not persist recovery checkpoint";
        }
    }
    if(m_onState)m_onState(m_state);
}
void Batch3DExecutionService::complete(){
    Notifications::post(QString("3D Batch завершён: %1 успешно, %2 ошибок").arg(m_completedCount).arg(m_failedCount),m_failedCount?"warning":"success",{},true);
    m_isRunning=false;publish();auto cb=std::move(m_onBatchFinished);m_onState={};m_onProgress={};m_onPackFinished={};
    emit batchCompleted(m_completedCount,m_failedCount);if(cb)cb(m_completedCount,m_failedCount);
}
bool Batch3DExecutionService::startBatch(const Core::Batch::BatchPrepareNodeState& state,ProgressCallback progress,PackFinishedCallback finished,BatchFinishedCallback done,QString* error,StateCallback changed,const QString& checkpointId,const QString& providerId,const ThreeDRequest& settings) {
    if(m_isRunning){if(error)*error="A 3D batch is already in progress";return false;}
    auto& chosen=provider(providerId.isEmpty()?QString(ThreeDProviders::kDefault):providerId);
    if(!checkpointId.isEmpty() && checkpointPath(checkpointId).isEmpty()){if(error)*error="Invalid checkpoint ID";return false;}
    m_pendingPacks.clear();QSet<QString> ids;
    m_inputSnapshot=std::make_unique<QTemporaryDir>();
    if(!m_inputSnapshot->isValid()){if(error)*error="Cannot create immutable batch input snapshot";return false;}
    for(const auto& p:state.packs){
        if(!p.enabled || p.status=="success")continue;
        if(p.id.isEmpty() || ids.contains(p.id)){if(error)*error="Missing or duplicate pack identity";return false;}ids.insert(p.id);
        if(p.status=="interrupted" && p.taskId.isEmpty()){if(error)*error="Submission outcome unknown. Verify the remote task before retrying this pack.";return false;}
        if(!p.taskId.isEmpty() && (p.status=="interrupted" || p.status=="running" || p.status=="uploading" || p.status=="queued")){m_pendingPacks.push_back(p);continue;}
        auto frozen=p;bool active=false;
        for(const auto& key:{QString("front"),QString("left"),QString("back"),QString("right")}){
            const auto path=p.views.getView(key);if(p.mutedViews.isMuted(key) || path.isEmpty())continue;
            if(!QFileInfo(path).isFile()){if(error)*error="Missing view image: "+path;return false;}active=true;
            const auto target=m_inputSnapshot->filePath(QString::number(m_pendingPacks.size())+"-"+key+"."+QFileInfo(path).suffix());
            if(!QFile::copy(path,target)){if(error)*error="Cannot snapshot view image: "+path;return false;}frozen.views.setView(key,target);
        }
        if(!active && p.taskId.isEmpty()){if(error)*error="Pack has no active views: "+p.name;return false;}
        m_pendingPacks.push_back(frozen);
    }
    if(m_pendingPacks.empty()){if(error)*error="No unfinished enabled packs to run";return false;}
    m_checkpointId=checkpointId;m_provider=&chosen;m_settings=settings;
    ++m_epoch;m_state=state;m_isRunning=true;m_totalCount=int(m_pendingPacks.size());m_completedCount=0;m_failedCount=0;m_activeTasks.clear();
    m_onProgress=std::move(progress);m_onPackFinished=std::move(finished);m_onBatchFinished=std::move(done);m_onState=std::move(changed);
    publish();
    if(m_checkpointFailed){m_failedCount=m_totalCount;for(auto& p:m_state.packs)if(p.enabled && p.status!="success"){p.status="failed";p.error="Cannot persist recovery checkpoint; no request submitted";}complete();if(error)*error="Cannot persist recovery checkpoint; no request submitted";return false;}
    processNextQueue();return true;
}
void Batch3DExecutionService::cancelBatch(){
    if(!m_isRunning)return;
    ++m_epoch;m_isRunning=false;const auto tasks=m_activeTasks;m_activeTasks.clear();m_pendingPacks.clear();
    for(auto& p:m_state.packs)if(tasks.contains(p.id)){p.status="interrupted";p.error="Monitoring stopped; remote task may continue. Resume will not submit again.";}
    for(const auto& id:tasks)m_provider->cancelTask(id);
    complete();
}
void Batch3DExecutionService::processNextQueue(){
    if(!m_isRunning)return;
    const auto epoch=m_epoch;
    const bool tripo=m_provider->id()==QLatin1String("tripo");
    // Tripo runs 2 tasks at once as before; Hy3D allows 3 by default (a 429 is retried by its client).
    while(m_isRunning && epoch==m_epoch && m_activeTasks.size()<m_provider->maxParallelTasks() && !m_pendingPacks.empty()){
        const auto pack=m_pendingPacks.front();m_pendingPacks.erase(m_pendingPacks.begin());const auto packId=pack.id;
        ThreeDRequest req;
        if(tripo){
            if(m_ownTripo)req.model.clear();else req.model=TripoClient::instance().getModelVersion();
        } else {
            req=m_settings;req.model=m_provider->normalizeModel(m_settings.model);
            req.options.remove("style"); // styles are for text input only
        }
        req.frontImagePath=pack.mutedViews.front?QString():pack.views.front;req.leftImagePath=pack.mutedViews.left?QString():pack.views.left;
        req.backImagePath=pack.mutedViews.back?QString():pack.views.back;req.rightImagePath=pack.mutedViews.right?QString():pack.views.right;
        if(tripo && !req.frontImagePath.isEmpty() && !req.leftImagePath.isEmpty() && !req.backImagePath.isEmpty() && !req.rightImagePath.isEmpty())req.mode="multiview_to_3d";
        else {req.mode="image_to_3d";if(req.frontImagePath.isEmpty())req.frontImagePath=!req.leftImagePath.isEmpty()?req.leftImagePath:!req.backImagePath.isEmpty()?req.backImagePath:req.rightImagePath;}
        // Hy3D takes one image (multiview needs hosted URLs): the front view, else the first active one.
        if(!tripo){req.leftImagePath.clear();req.backImagePath.clear();req.rightImagePath.clear();req.prompt.clear();}
        auto progress=[this,epoch,packId](int pct,const QString& status){if(!m_isRunning || epoch!=m_epoch)return;
            for(auto& p:m_state.packs)if(p.id==packId){p.progress=pct;p.status=status.startsWith("Uploading")?"uploading":"running";}
            publish();if(m_onProgress)m_onProgress(packId,pct);
        };
        auto result=[this,epoch,packId](bool ok,const ThreeDResult& r){if(!m_isRunning || epoch!=m_epoch)return;
            m_activeTasks.remove(packId);if(ok)++m_completedCount;else ++m_failedCount;
            for(auto& p:m_state.packs)if(p.id==packId){p.status=ok?"success":r.status=="cancelled"?"interrupted":r.status;p.progress=ok?100:0;p.taskId=r.taskId;p.modelUrl=r.modelUrl;p.renderedImageUrl=r.renderUrl;p.error=r.errorMessage;}
            publish();if(m_onPackFinished)m_onPackFinished(packId,ok,r.modelUrl,r.renderUrl,r.errorMessage);
            emit batchProgressChanged(m_completedCount+m_failedCount,m_totalCount,m_state.batchProgressPercent);
            if(m_pendingPacks.empty() && m_activeTasks.empty())complete();else processNextQueue();
        };
        const bool resume=!pack.taskId.isEmpty() && (pack.status=="interrupted" || pack.status=="running" || pack.status=="uploading" || pack.status=="queued");
        for(auto& p:m_state.packs)if(p.id==packId){p.status=resume?"running":"uploading";p.error.clear();}
        const auto id=resume?m_provider->resumeGeneration(pack.taskId,req.model,progress,result):m_provider->startGeneration(req,progress,result);
        m_activeTasks.insert(packId,id);publish();if(m_checkpointFailed){cancelBatch();return;}
    }
}

bool Batch3DExecutionService::exportBatchPacksZip(
    const std::vector<Core::Batch::BatchPreparePack>& packs,
    const QString& assetBaseName,
    const QString& destinationZipPath,
    QString* error
) {
    if (packs.empty()) {
        if (error) *error = "No packs available to export";
        return false;
    }

    QSaveFile file(destinationZipPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }

    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);

    struct ZipEntry {
        QByteArray name;
        quint32 offset{0};
        quint32 crc{0};
        quint32 size{0};
    };
    QVector<ZipEntry> entries;
    QJsonArray manifestPacks;

    auto appendFile = [&](const QByteArray& entryName, QIODevice& source) -> bool {
        if (file.pos() > std::numeric_limits<quint32>::max() || entries.size()>=65535 || entryName.size()>65535) return false;
        ZipEntry e{entryName, static_cast<quint32>(file.pos()), 0, 0};

        stream << static_cast<quint32>(0x04034b50)
               << static_cast<quint16>(20)
               << static_cast<quint16>(0x808)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0x21)
               << static_cast<quint32>(0)
               << static_cast<quint32>(0)
               << static_cast<quint32>(0)
               << static_cast<quint16>(entryName.size())
               << static_cast<quint16>(0);
        file.write(entryName);

        static const auto crcTable = [] {
            std::array<quint32, 256> table{};
            for (quint32 i = 0; i < 256; ++i) {
                auto val = i;
                for (int b = 0; b < 8; ++b) val = (val >> 1) ^ ((val & 1) ? 0xedb88320u : 0u);
                table[i] = val;
            }
            return table;
        }();

        quint32 crc = 0xffffffff;
        quint64 size = 0;
        while (!source.atEnd()) {
            const auto chunk = source.read(64 * 1024);
            if (chunk.isEmpty()) return false;
            size += chunk.size();
            if (size > std::numeric_limits<quint32>::max() || file.pos() + chunk.size() > std::numeric_limits<quint32>::max()) return false;
            for (unsigned char b : chunk) crc = (crc >> 8) ^ crcTable[(crc ^ b) & 0xff];
            if (file.write(chunk) != chunk.size()) return false;
        }
        e.crc = crc ^ 0xffffffff;
        e.size = static_cast<quint32>(size);
        stream << static_cast<quint32>(0x08074b50) << e.crc << e.size << e.size;
        entries.push_back(e);
        return stream.status() == QDataStream::Ok;
    };

    for (size_t i = 0; i < packs.size(); ++i) {
        const auto& pack = packs[i];
        QString safeName=pack.name;safeName.replace(QRegularExpression("[^\\wа-яА-Я-]"),"_");
        QString folder=QString("Pack_%1_%2").arg(i+1).arg(safeName);

        const struct { QString slot; QString path; } views[4] = {
            {"front", pack.views.front},
            {"left", pack.views.left},
            {"back", pack.views.back},
            {"right", pack.views.right}
        };

        QJsonObject packObj = pack.toJson();
        packObj["folder"] = folder;
        manifestPacks.append(packObj);

        for (const auto& v : views) {
            if(v.path.isEmpty() || pack.mutedViews.isMuted(v.slot))continue;
            QImage image(v.path);QByteArray bytes;QBuffer encoded(&bytes);encoded.open(QIODevice::WriteOnly);
            if(image.isNull() || !image.save(&encoded,"PNG")){if(error)*error="Cannot export view: "+v.path;return false;}
            QBuffer source(&bytes);source.open(QIODevice::ReadOnly);
            if(!appendFile(QString("%1/%2.png").arg(folder,v.slot).toUtf8(),source)){if(error)*error="ZIP entry write failed";return false;}
        }
    }

    QByteArray manifestBytes = QJsonDocument(QJsonObject{
        {"format", "PromptModifier2.BatchPrepare"},
        {"version", 1},
        {"assetBaseName", assetBaseName},
        {"packs", manifestPacks}
    }).toJson(QJsonDocument::Indented);

    QBuffer manifestBuf(&manifestBytes);
    manifestBuf.open(QIODevice::ReadOnly);
    if(entries.isEmpty()){if(error)*error="No active view images to export";return false;}
    if(!appendFile("manifest.json", manifestBuf)){if(error)*error="Manifest write failed";return false;}

    const auto centralStart = file.pos();
    for (const auto& e : entries) {
        stream << static_cast<quint32>(0x02014b50)
               << static_cast<quint16>(20)
               << static_cast<quint16>(20)
               << static_cast<quint16>(0x808)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0x21)
               << e.crc << e.size << e.size
               << static_cast<quint16>(e.name.size())
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint32>(0)
               << e.offset;
        file.write(e.name);
    }

    const auto centralSize = file.pos() - centralStart;
    if(centralStart>std::numeric_limits<quint32>::max() || centralSize>std::numeric_limits<quint32>::max()){if(error)*error="ZIP32 size limit exceeded";return false;}
    stream << static_cast<quint32>(0x06054b50)
           << static_cast<quint16>(0)
           << static_cast<quint16>(0)
           << static_cast<quint16>(entries.size())
           << static_cast<quint16>(entries.size())
           << static_cast<quint32>(centralSize)
           << static_cast<quint32>(centralStart)
           << static_cast<quint16>(0);

    if (stream.status() != QDataStream::Ok || !file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    Notifications::fileSaved(destinationZipPath, "ZIP-архив успешно сохранён");
    return true;
}

} // namespace Services
