#pragma once
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QMap>

namespace Services {
// Provider-independent editor/frame input. Defaults preserve existing documents.
struct ImageRequest {
    QString provider{"gemini"};
    QJsonObject providerOptions;
    QString prompt, model{"gemini-2.5-flash-image"}, aspectRatio{"1:1"}, resolution{"1K"};
    QString quality{"high"}, outputFormat{"png"}; // Local result encoding, not an unsupported cloud API parameter.
    QMap<QString,QByteArray> originalInputs; // Owned immutable upload bytes captured before queue admission.
    QStringList images;
    QMap<QString,QStringList> imageRoles; // Explicit a/b roles; legacy images remain compatible.
    QString maskPath, nodeTitle, owner;
    bool outpaint{false};
    bool fitImages{false}, crop169{false}, autoSave{false};
    int frame{0};
    QString outpaintPrompt;
    QString generationToken;
};

struct ImageResult {
    QStringList paths;
    QJsonArray artifacts; // Named provider outputs, original identity, dimensions and remote provenance.
    QString primary() const { return paths.value(0); }
};

enum class ProviderErrorKind { None, Validation, MissingCapability, Transport, SubmissionUnknown, RemoteExecution, Retrieval, Cancelled };
struct ProviderError { ProviderErrorKind kind{ProviderErrorKind::None}; QString message; };
struct ImageProviderCapabilities {
    QString id;
    bool references{false}, mask{false}, outpaint{false}, deferredBatch{false};
    bool multipleOutputs{false}, targetedCancellation{false};
};
}
