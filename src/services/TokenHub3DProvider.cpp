#include "TokenHub3DProvider.h"
#include "TokenHub3DModels.h"
#include <QTimer>
#include <QUuid>

namespace Services {

namespace {
ThreeDResult fromTokenHub(const TokenHub3DResult &result) {
    ThreeDResult out;
    out.taskId = result.taskId;
    out.status = result.status;
    out.modelUrl = result.modelUrl;
    out.renderUrl = result.previewUrl;
    out.errorMessage = result.errorMessage;
    return out;
}

// The node and batch know "uploading", "queued" and "running" (as Tripo reports them).
ThreeDProvider::Progress commonProgress(ThreeDProvider::Progress progress) {
    return [progress = std::move(progress)](int value, const QString &status) {
        if (!progress) return;
        if (status == "in_progress") progress(value, "running");
        else if (status == "queued" || status.startsWith("waiting")) progress(value, "queued");
        else progress(value, "Uploading");
    };
}
} // namespace

TokenHub3DProvider::TokenHub3DProvider(TokenHub3DClient &client, QObject *parent) : ThreeDProvider(parent), m_client(client) {
    connect(&m_client, &TokenHub3DClient::taskSubmitted, this, &ThreeDProvider::taskSubmitted);
}

QString TokenHub3DProvider::credentialsError() const {
    return m_client.hasApiKey() ? QString() : QStringLiteral("TokenHub API key is missing. Add it in Settings > API keys (Tencent Hy3D).");
}

std::vector<ThreeDModel> TokenHub3DProvider::models() const {
    std::vector<ThreeDModel> list;
    for (const auto &option : TokenHub3D::models())
        list.push_back({QString::fromLatin1(option.id), QString::fromLatin1(option.label), QString::fromLatin1(option.badge)});
    return list;
}

QString TokenHub3DProvider::defaultModel() const { return QString::fromLatin1(TokenHub3D::kDefaultModel); }

QString TokenHub3DProvider::normalizeModel(const QString &id) const { return TokenHub3D::normalizeModel(id); }

ThreeDCapabilities TokenHub3DProvider::capabilities(const QString &model) const {
    ThreeDCapabilities caps;
    caps.textInput = true;
    caps.imageInput = true;
    caps.multiviewInput = false;
    caps.textureToggle = true;
    caps.pbr = true;
    caps.faceStrict = true;
    for (const char *res : TokenHub3D::kTextureResolutions) caps.textureResolutions << QString::fromLatin1(res);
    for (const auto &style : TokenHub3D::styles()) caps.styles << QString::fromLatin1(style.id);
    caps.seamless = true;
    caps.bakeLighting = true;
    caps.balance = false;
    caps.remoteCancel = false;
    caps.usdPerCredit = TokenHub3D::kUsdPerCredit;
    if (const auto *option = TokenHub3D::findModel(TokenHub3D::normalizeModel(model))) {
        caps.minFaces = option->minFaces;
        caps.maxFaces = option->maxFaces;
        caps.creditsTextured = option->creditsTextured;
        caps.creditsGeometry = option->creditsGeometry;
    }
    return caps;
}

TokenHub3DRequest TokenHub3DProvider::toTokenHubRequest(const ThreeDRequest &request, QString *error) {
    TokenHub3DRequest req;
    if (error) error->clear();
    req.model = TokenHub3D::normalizeModel(request.model);
    if (request.mode == "text_to_3d") {
        req.prompt = request.prompt.trimmed();
    } else {
        const bool extraViews = !request.leftImagePath.isEmpty() || !request.backImagePath.isEmpty() || !request.rightImagePath.isEmpty();
        if (request.mode == "multiview_to_3d" && extraViews && error)
            *error = "Multiview is not supported for Tencent Hy3D yet. Use one image or a text prompt.";
        req.imagePath = request.frontImagePath;
        req.prompt = request.prompt.trimmed(); // the client refuses image + prompt with a clear message
    }
    req.generateType = request.texture ? "Normal" : "Geometry";
    req.enablePbr = request.pbr;
    req.faceCount = request.faceLimit;
    const auto &o = request.options;
    req.faceStrict = o.value("face_strict", false).toBool();
    req.style = o.value("style").toString();
    req.seamless = o.value("seamless", false).toBool();
    req.textureResolution = o.value("tex_res").toString();
    req.bakeLighting = o.value("bake_lighting", false).toBool();
    return req;
}

QString TokenHub3DProvider::startGeneration(const ThreeDRequest &request, Progress progress, Done done) {
    QString error;
    const auto req = toTokenHubRequest(request, &error);
    if (!error.isEmpty()) {
        // Same contract as a client failure: a local id now, the callback on the next turn.
        const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QTimer::singleShot(0, this, [done, error] {
            ThreeDResult result;
            result.status = "failed";
            result.errorMessage = error;
            if (done) done(false, result);
        });
        return id;
    }
    return m_client.startGeneration(req, commonProgress(std::move(progress)), [done = std::move(done)](bool ok, const TokenHub3DResult &result) {
        if (done) done(ok, fromTokenHub(result));
    });
}

QString TokenHub3DProvider::resumeGeneration(const QString &remoteId, const QString &model, Progress progress, Done done) {
    return m_client.resumeGeneration(remoteId, model, commonProgress(std::move(progress)), [done = std::move(done)](bool ok, const TokenHub3DResult &result) {
        if (done) done(ok, fromTokenHub(result));
    });
}

} // namespace Services
