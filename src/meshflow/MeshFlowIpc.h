#pragma once
#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QString>

// Shared by MeshFlowPipelineManager (server, one resident instance per user) and
// PromptModifier2 / MeshFlow Motion (clients). MeshFlow acts on "activate" (bring the
// running window to front, used for the single-instance launch), "project.open" (switch to
// the pack folder projectPath and show page, default "media_gallery"; sent by MeshFlow
// Motion) and job.* (agent jobs). The other types are the agreed format for the future
// PM2 <-> MeshFlow exchange; MeshFlow logs them as received.
//
// Transport: QLocalSocket, one compact JSON object per line (UTF-8, '\n' terminated):
//   {"protocol":"meshflow","version":1,"type":"<type>","payload":{...}}
//
// Types and payloads:
//   activate          {}
//   project.open      {"projectId":"...","projectPath":"D:/Art/Desert_Stones","name":"Desert Stones","page":"media_gallery"}
//   concepts.add      {"projectId":"...","conceptPaths":["D:/.../concept_01.png"],"metadata":{...}}
//   job.submit        {"projectId":"...","jobId":"...","tool":"package.build_archives","arguments":{...}}
//   job.status        {"jobId":"...","state":"queued|running|done|failed|cancelled","message":"..."}
namespace MeshFlowIpc {
inline constexpr int ProtocolVersion=1;
inline const QString ExecutableName=QStringLiteral("MeshFlowPipelineManager.exe");
inline const QString TypeActivate=QStringLiteral("activate");
inline const QString TypeProjectOpen=QStringLiteral("project.open");
inline const QString TypeConceptsAdd=QStringLiteral("concepts.add");
inline const QString TypeJobSubmit=QStringLiteral("job.submit");
inline const QString TypeJobStatus=QStringLiteral("job.status");

inline QString serverName() {
    QString user=qEnvironmentVariable("USERNAME");
    user.removeIf([](QChar c){return !c.isLetterOrNumber();});
    return QStringLiteral("MeshFlowPipelineManager-")+(user.isEmpty()?QStringLiteral("default"):user.toLower());
}
inline QByteArray encode(const QString& type,const QJsonObject& payload={}) {
    QJsonObject message{{"protocol","meshflow"},{"version",ProtocolVersion},{"type",type},{"payload",payload}};
    return QJsonDocument(message).toJson(QJsonDocument::Compact)+'\n';
}
// Returns an empty object for anything that is not a MeshFlow message.
inline QJsonObject decode(const QByteArray& line) {
    const auto document=QJsonDocument::fromJson(line.trimmed());
    if(!document.isObject())return {};
    const auto message=document.object();
    if(message.value("protocol").toString()!=QLatin1String("meshflow") || message.value("type").toString().isEmpty())return {};
    return message;
}
// Delivers one message to the running instance; false when none listens.
inline bool sendToRunning(const QString& type,const QJsonObject& payload={},int timeoutMs=300) {
    QLocalSocket socket;
    socket.connectToServer(serverName());
    if(!socket.waitForConnected(timeoutMs))return false;
    socket.write(encode(type,payload));
    const bool written=socket.waitForBytesWritten(timeoutMs);
    socket.disconnectFromServer();
    return written;
}
inline bool isRunning(int timeoutMs=200) {
    QLocalSocket socket;
    socket.connectToServer(serverName());
    const bool connected=socket.waitForConnected(timeoutMs);
    if(connected)socket.disconnectFromServer();
    return connected;
}
}
