#pragma once
#include "ToolTypes.h"
#include <QMutex>
#include <QStringList>

namespace MeshFlow {
// File-system boundary for agents. An agent never touches the disk itself: it can
// only call registered tools, and every path argument of such a call must lie inside
// a root the user granted in the UI (the chosen project folder and output folder).
// UI calls are the user's own choices and are not restricted.
class PathPolicy {
public:
    void allow(const QString& root);
    void revokeAll();
    QStringList allowedRoots() const;
    bool isAllowed(const QString& path) const;
    // Checks every path named by descriptor.pathArguments inside arguments.
    // Keys: "name" (string), "name[]" (array of strings), "name[].field" (array of objects).
    QString violation(const ToolDescriptor& descriptor,const QJsonObject& arguments) const;
    static QStringList collectPaths(const QStringList& keys,const QJsonObject& arguments);
    static QString normalize(const QString& path);
private:
    mutable QMutex m_mutex;
    QStringList m_roots;
};
}
