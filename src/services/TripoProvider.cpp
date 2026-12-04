#include "TripoProvider.h"
#include "TripoModels.h"

namespace Services {

TripoProvider::TripoProvider(TripoClient &client, QObject *parent) : ThreeDProvider(parent), m_client(client) {
    connect(&m_client, &TripoClient::taskSubmitted, this, &ThreeDProvider::taskSubmitted);
}

QString TripoProvider::credentialsError() const {
    if (!m_client.isEnabled()) return QStringLiteral("Tripo is turned off in Settings.");
    if (!m_client.hasApiKey()) return QStringLiteral("Tripo API key is missing. Add it in Settings > API keys.");
    return {};
}

std::vector<ThreeDModel> TripoProvider::models() const {
    std::vector<ThreeDModel> list;
    for (const auto &option : Tripo::models())
        list.push_back({QString::fromLatin1(option.id), QString::fromLatin1(option.label), QString::fromLatin1(option.badge)});
    return list;
}

QString TripoProvider::defaultModel() const { return QString::fromLatin1(Tripo::kDefaultModel); }

QString TripoProvider::normalizeModel(const QString &id) const { return Tripo::normalizeModel(id); }

ThreeDCapabilities TripoProvider::capabilities(const QString &model) const {
    ThreeDCapabilities caps;
    caps.imageInput = true;
    caps.multiviewInput = true;
    caps.textureToggle = true;
    caps.pbr = true;
    if (const auto *option = Tripo::findModel(Tripo::normalizeModel(model))) {
        caps.maxFaces = option->maxFaces;
        caps.maxQuadFaces = option->maxQuadFaces;
        caps.quad = option->maxQuadFaces > 0;
    }
    caps.textureQualities = {"standard", "detailed", "extreme"};
    caps.balance = true;
    caps.remoteCancel = false;
    return caps;
}

TripoGenerateRequest TripoProvider::toTripoRequest(const ThreeDRequest &request) {
    TripoGenerateRequest req;
    req.mode = request.mode;
    req.frontImagePath = request.frontImagePath;
    req.leftImagePath = request.leftImagePath;
    req.backImagePath = request.backImagePath;
    req.rightImagePath = request.rightImagePath;
    req.prompt = request.prompt;
    if (!request.model.isEmpty()) req.modelVersion = request.model;
    req.texture = request.texture;
    req.pbr = request.pbr;
    req.faceLimit = request.faceLimit;
    const auto &o = request.options;
    req.textureQuality = o.value("texture_quality", req.textureQuality).toString();
    req.textureAlignment = o.value("texture_alignment", req.textureAlignment).toString();
    req.quadMesh = o.value("quad", req.quadMesh).toBool();
    req.modelSeed = o.value("model_seed", req.modelSeed).toInt();
    req.textureSeed = o.value("texture_seed", req.textureSeed).toInt();
    return req;
}

ThreeDResult TripoProvider::fromTripoResult(const TripoTaskResult &result) {
    ThreeDResult out;
    out.taskId = result.taskId;
    out.status = result.status;
    out.progress = result.progress;
    out.modelUrl = result.output.modelUrl;
    out.renderUrl = result.output.renderedImageUrl;
    out.errorMessage = result.errorMessage;
    return out;
}

QString TripoProvider::startGeneration(const ThreeDRequest &request, Progress progress, Done done) {
    return m_client.startGeneration(toTripoRequest(request), std::move(progress),
                                    [done = std::move(done)](bool ok, const TripoTaskResult &result) {
                                        if (done) done(ok, fromTripoResult(result));
                                    });
}

QString TripoProvider::resumeGeneration(const QString &remoteId, const QString &, Progress progress, Done done) {
    return m_client.resumeGeneration(remoteId, std::move(progress),
                                     [done = std::move(done)](bool ok, const TripoTaskResult &result) {
                                         if (done) done(ok, fromTripoResult(result));
                                     });
}

} // namespace Services
