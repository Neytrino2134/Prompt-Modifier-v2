#pragma once
#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>
#include <QUrl>
#include "../core/execution/ImageRequest.h"
#include "../canvas/NodeEntity.h"

namespace Services {
struct ComfyBinding { QString nodeId, input; };
// UI JSON is preserved separately; only explicit API exports are executable here.
class ComfyWorkflow {
public:
    static bool parseApi(const QByteArray& bytes, QJsonObject* graph, QString* error);
    static bool validate(const QJsonObject& graph, QString* error);
    static bool bind(QJsonObject* graph, const ComfyBinding& binding, const QJsonValue& value, QString* error);
    static bool endpoint(const QString& text,QUrl* normalized,QString* error);
    static QStringList outputNodes(const QJsonObject& graph);
    static bool prepare(ImageRequest* request,const QJsonObject& graph,QStringList outputs,
                        const QString& serverUrl,bool internalPrompt,const ComfyBinding& promptBinding,QString* error);
    static QStringList classes(const QJsonObject& graph);
    static QStringList serverImageNames(const QJsonObject& graph);
    static bool prepareNode(ImageRequest* request,const Canvas::NodeEntity& node,QString* error);
};
}
