#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QString>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <functional>
#include <memory>
#include "GenerationQueue.h"
#include "../core/execution/ImageRequest.h"

namespace Services {

class GeminiClient : public QObject {
    Q_OBJECT

public:
    static GeminiClient& instance();

    void setApiKey(const QString& apiKey);
    QString getApiKey() const;
    bool hasApiKey() const;
    QString submitImage(const ImageRequest& request, GenerationQueue::Done callback);
    static QJsonObject buildImagePayload(const ImageRequest& request, QString* error);

    // Asynchronous AI Operations
    void testConnection(std::function<void(bool success, const QString& message)> callback);

    void enhancePrompt(
        const QString& inputPrompt,
        bool technicalPrompt,
        std::function<void(bool success, const QString& result)> callback
    );

    // Prompt Processor: safe / technical instructions and an explicit Flash or Pro model.
    void enhancePrompt(
        const QString& concepts,
        bool safePrompt,
        bool technicalPrompt,
        bool proModel,
        std::function<void(bool success, const QString& result)> callback
    );

    void translateToPrompt(
        const QString& sourceText,
        const QString& targetLang,
        std::function<void(bool success, const QString& result)> callback
    );

    void analyzePromptStructure(
        const QString& prompt,
        bool softPrompt,
        std::function<void(bool success, const QString& result)> callback
    );

    void sanitizePrompt(
        const QString& prompt,
        std::function<void(bool success, const QString& result)> callback
    );

    void analyzeImage(
        const QString& imagePath,
        const QString& instruction,
        std::function<void(bool success, const QString& result)> callback,
        bool proModel = false
    );

    void sendChatMessage(
        const QString& userMessage,
        const QString& systemInstruction,
        std::function<void(bool success, const QString& result)> callback
    );

    void generateImage(
        const QString& prompt,
        const QString& model,
        const QString& aspectRatio,
        const QString& resolution,
        std::function<void(bool success, const QString& savedImagePath, const QString& errorMsg)> callback
    );

    void editImage(
        const QString& sourceImagePath,
        const QString& styleOrMaskPath,
        const QString& editPrompt,
        const QString& aspectRatio,
        const QString& resolution,
        bool outpaint,
        std::function<void(bool success, const QString& savedImagePath, const QString& errorMsg)> callback
    );

signals:
    void apiKeyChanged(const QString& newKey);
    void requestStarted(const QString& actionDescription);
    void requestFinished(const QString& actionDescription, bool success);

private:
    friend class ImageExecutionService;
    explicit GeminiClient(QObject* parent = nullptr);
    ~GeminiClient() override = default;

    void postEnhancement(const QString& model, const QString& systemInstruction, const QString& userText,
                         std::function<void(bool success, const QString& result)> callback);
    QString getOutputDir() const;
    QString imageToBase64(const QString& path, QString* outMimeType = nullptr) const;
    GenerationQueue::Cancel dispatchImage(const ImageRequest& request, GenerationQueue::Done callback);

    QNetworkAccessManager m_nam;
    QString m_apiKey;
};

} // namespace Services
