#pragma once
#include <QString>
#include <QStringList>
#include <QJsonObject>

namespace Services {
// Provider-independent editor/frame input. Defaults preserve existing documents.
struct ImageRequest {
    QString provider{"gemini"};
    QJsonObject providerOptions;
    QString prompt, model{"gemini-2.5-flash-image"}, aspectRatio{"1:1"}, resolution{"1K"};
    QStringList images;
    QString maskPath, nodeTitle, owner;
    bool outpaint{false};
    bool fitImages{false}, crop169{false}, autoSave{false};
    int frame{0};
    QString outpaintPrompt;
    QString generationToken;
};

enum class ProviderErrorKind { None, Validation, MissingCapability, Transport, SubmissionUnknown, RemoteExecution, Retrieval, Cancelled };
struct ProviderError { ProviderErrorKind kind{ProviderErrorKind::None}; QString message; };
struct ImageProviderCapabilities {
    QString id;
    bool references{false}, mask{false}, outpaint{false}, deferredBatch{false};
    bool multipleOutputs{false}, targetedCancellation{false};
};
}
