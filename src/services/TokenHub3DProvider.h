#pragma once

#include "ThreeDProvider.h"
#include "TokenHub3DClient.h"

namespace Services {

// Tencent Hy3D through LLM Service TokenHub. One image or a text prompt; multiview is not supported
// yet (the API takes extra views only as URLs).
class TokenHub3DProvider : public ThreeDProvider {
    Q_OBJECT

public:
    explicit TokenHub3DProvider(TokenHub3DClient &client, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("hy3d"); }
    QString displayName() const override { return QStringLiteral("Tencent Hy3D"); }
    bool hasCredentials() const override { return m_client.hasApiKey(); }
    QString credentialsError() const override;
    QString endpoint() const override { return m_client.apiBase(); }

    std::vector<ThreeDModel> models() const override;
    QString defaultModel() const override;
    QString normalizeModel(const QString &id) const override;
    ThreeDCapabilities capabilities(const QString &model) const override;
    int maxParallelTasks() const override { return 3; }

    QString startGeneration(const ThreeDRequest &request, Progress progress, Done done) override;
    QString resumeGeneration(const QString &remoteId, const QString &model, Progress progress, Done done) override;
    void cancelTask(const QString &id) override { m_client.cancelTask(id); }

    // Empty error: the request maps; otherwise a message for the node.
    static TokenHub3DRequest toTokenHubRequest(const ThreeDRequest &request, QString *error);

private:
    TokenHub3DClient &m_client;
};

} // namespace Services
