#pragma once
#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>

namespace Services {
struct ComfyBinding { QString nodeId, input; };
// UI JSON is preserved separately; only explicit API exports are executable here.
class ComfyWorkflow {
public:
    static bool parseApi(const QByteArray& bytes, QJsonObject* graph, QString* error);
    static bool validate(const QJsonObject& graph, QString* error);
    static bool bind(QJsonObject* graph, const ComfyBinding& binding, const QJsonValue& value, QString* error);
    static QStringList classes(const QJsonObject& graph);
    static QStringList serverImageNames(const QJsonObject& graph);
};
}
