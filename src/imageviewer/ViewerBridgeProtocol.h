#pragma once
#include <QByteArray>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRect>
#include <QString>
#include <QStringList>

// Shared by PromptModifierImageViewer (client) and PromptModifier2 (server).
// Transport: QLocalSocket, one compact JSON object per line in each direction.
//   request: {"version":1,"action":"send_images","target":"image_viewer|image_input|image_editor","files":[...]}
//            {"version":1,"action":"clipboard_hub"} / {"version":1,"action":"screenshot"}
//            {"version":1,"action":"clipboard_history|image_to_text","files":[one image]}  (PromptModifierScreenshot)
//   reply:   {"ok":true,"queued":false,"count":N} or {"ok":false,"error":"..."}
// A missing "action" means send_images, so first-version viewers keep working.
namespace ImageBridge {
inline constexpr int ProtocolVersion=1;
inline constexpr int MaxFiles=256;
inline const QString TargetImageViewer=QStringLiteral("image_viewer");
inline const QString TargetImageInput=QStringLiteral("image_input");
inline const QString TargetImageEditor=QStringLiteral("image_editor");
inline const QString ActionSendImages=QStringLiteral("send_images");
inline const QString ActionClipboardHub=QStringLiteral("clipboard_hub");
inline const QString ActionScreenshot=QStringLiteral("screenshot");
// Compact always-on-top Clipboard HUB for the screenshot tool's capture overlay.
// The request carries the global rectangle the HUB window must take ("rect":[x,y,w,h]).
inline const QString ActionCaptureHub=QStringLiteral("capture_hub");
inline const QString ActionCaptureHubHide=QStringLiteral("capture_hub_hide");
// The screenshot tool hands a capture to PromptModifier's clipboard history or its text recognizer.
inline const QString ActionClipboardHistory=QStringLiteral("clipboard_history");
inline const QString ActionImageToText=QStringLiteral("image_to_text");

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
    QString action=ActionSendImages;
    QRect area; // ActionCaptureHub only
    bool sendsImages() const {return action==ActionSendImages;}
    bool carriesFiles() const {return sendsImages()||action==ActionClipboardHistory||action==ActionImageToText;}
};
inline Request commandRequest(const QString& action) {Request request;request.action=action;return request;}

inline QByteArray encodeRequest(const Request& request) {
    QJsonObject object{{"version",ProtocolVersion},{"action",request.action}};
    if(request.carriesFiles()) {
        QJsonArray files;for(const auto& file:request.files)files.append(file);
        object["files"]=files;
    }
    if(request.sendsImages())object["target"]=request.target;
    if(request.action==ActionCaptureHub)object["rect"]=QJsonArray{request.area.x(),request.area.y(),request.area.width(),request.area.height()};
    return QJsonDocument(object).toJson(QJsonDocument::Compact)+'\n';
}
// Only absolute paths to existing local files survive; the caller decides which formats it can import.
inline bool decodeRequest(const QByteArray& line,Request* request,QString* error) {
    const auto object=QJsonDocument::fromJson(line.trimmed()).object();
    if(object.value("version").toInt()!=ProtocolVersion){*error=QStringLiteral("Unsupported bridge protocol");return false;}
    request->action=object.value("action").toString(ActionSendImages);
    request->target.clear();request->files.clear();
    request->area=QRect();
    if(request->action==ActionCaptureHub) {
        const auto rect=object.value("rect").toArray();
        if(rect.size()==4)request->area=QRect(rect[0].toInt(),rect[1].toInt(),rect[2].toInt(),rect[3].toInt());
        return true;
    }
    if(request->action==ActionClipboardHub||request->action==ActionScreenshot||request->action==ActionCaptureHubHide)return true;
    if(!request->carriesFiles()){*error=QStringLiteral("Unknown action: ")+request->action;return false;}
    if(request->sendsImages()) {
        request->target=object.value("target").toString();
        if(!validTarget(request->target)){*error=QStringLiteral("Unknown target: ")+request->target;return false;}
    }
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
