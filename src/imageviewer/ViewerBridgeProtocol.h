#pragma once
#include <QByteArray>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>

// Shared by PromptModifierImageViewer (client) and PromptModifier2 (server).
// Transport: QLocalSocket, one compact JSON object per line in each direction.
//   request: {"version":1,"target":"image_viewer|image_input|image_editor","files":[...]}
//   reply:   {"ok":true,"queued":false,"count":N} or {"ok":false,"error":"..."}
namespace ImageBridge {
inline constexpr int ProtocolVersion=1;
inline constexpr int MaxFiles=256;
inline const QString TargetImageViewer=QStringLiteral("image_viewer");
inline const QString TargetImageInput=QStringLiteral("image_input");
inline const QString TargetImageEditor=QStringLiteral("image_editor");

// Named pipes are machine-wide; keep each Windows user on their own channel.
inline QString serverName() {
    QString user=qEnvironmentVariable("USERNAME");
    user.removeIf([](QChar c){return !c.isLetterOrNumber();});
    return QStringLiteral("PromptModifier2-ImageBridge-")+(user.isEmpty()?QStringLiteral("default"):user.toLower());
}
inline bool validTarget(const QString& target) {
    return target==TargetImageViewer||target==TargetImageInput||target==TargetImageEditor;
}

struct Request {
    QString target;
    QStringList files;
};

inline QByteArray encodeRequest(const Request& request) {
    QJsonArray files;for(const auto& file:request.files)files.append(file);
    return QJsonDocument(QJsonObject{{"version",ProtocolVersion},{"target",request.target},{"files",files}}).toJson(QJsonDocument::Compact)+'\n';
}
// Only absolute paths to existing local files survive; the caller decides which formats it can import.
inline bool decodeRequest(const QByteArray& line,Request* request,QString* error) {
    const auto object=QJsonDocument::fromJson(line.trimmed()).object();
    if(object.value("version").toInt()!=ProtocolVersion){*error=QStringLiteral("Unsupported bridge protocol");return false;}
    request->target=object.value("target").toString();
    if(!validTarget(request->target)){*error=QStringLiteral("Unknown target: ")+request->target;return false;}
    request->files.clear();
    for(const auto& value:object.value("files").toArray()) {
        const QFileInfo file(value.toString());
        if(file.isAbsolute()&&file.isFile())request->files<<file.absoluteFilePath();
        if(request->files.size()>=MaxFiles)break;
    }
    if(request->files.isEmpty()){*error=QStringLiteral("No readable image files");return false;}
    return true;
}
inline QByteArray encodeReply(bool ok,const QString& error,int count=0,bool queued=false) {
    QJsonObject reply{{"ok",ok}};
    if(ok){reply["count"]=count;reply["queued"]=queued;}else reply["error"]=error;
    return QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n';
}
}
