#pragma once

#include "ThreeDProvider.h"
#include "TripoClient.h"

namespace Services {

// Tripo behind the provider interface. All work stays in TripoClient; this only maps the request.
class TripoProvider : public ThreeDProvider {
    Q_OBJECT

public:
    explicit TripoProvider(TripoClient &client, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("tripo"); }
    QString displayName() const override { return QStringLiteral("Tripo"); }
    bool isEnabled() const override { return m_client.isEnabled(); }
    bool hasCredentials() const override { return m_client.isEnabled() && m_client.hasApiKey(); }
    QString credentialsError() const override;
    QString endpoint() const override { return m_client.getApiBase(); }

    std::vector<ThreeDModel> models() const override;
    QString defaultModel() const override;
    QString normalizeModel(const QString &id) const override;
    ThreeDCapabilities capabilities(const QString &model) const override;

    QString startGeneration(const ThreeDRequest &request, Progress progress, Done done) override;
    QString resumeGeneration(const QString &remoteId, const QString &model, Progress progress, Done done) override;
    void cancelTask(const QString &id) override { m_client.cancelTask(id); }

    static TripoGenerateRequest toTripoRequest(const ThreeDRequest &request);
    static ThreeDResult fromTripoResult(const TripoTaskResult &result);

private:
    TripoClient &m_client;
};

} // namespace Services
