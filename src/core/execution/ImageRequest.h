#pragma once
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QMap>
#include <QCryptographicHash>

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
    QJsonObject recipe() const {
        QJsonObject roles;for(auto i=imageRoles.begin();i!=imageRoles.end();++i)roles[i.key()]=QJsonArray::fromStringList(i.value());
        QJsonArray originals;for(auto i=originalInputs.begin();i!=originalInputs.end();++i)originals.append(QJsonObject{{"path",i.key()},{"sha256",QString::fromLatin1(QCryptographicHash::hash(i.value(),QCryptographicHash::Sha256).toHex())},{"bytes",qint64(i.value().size())}});
        return {{"schemaVersion",1},{"provider",provider},{"providerOptions",providerOptions},{"prompt",prompt},{"model",model},
            {"aspectRatio",aspectRatio},{"resolution",resolution},{"quality",quality},{"outputFormat",outputFormat},
            {"images",QJsonArray::fromStringList(images)},{"imageRoles",roles},{"originalInputs",originals},{"maskPath",maskPath},
            {"outpaint",outpaint},{"outpaintPrompt",outpaintPrompt},{"fitImages",fitImages},{"crop169",crop169},{"autoSave",autoSave},
            {"nodeTitle",nodeTitle},{"owner",owner},{"frame",frame},{"generationToken",generationToken}};
    }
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
