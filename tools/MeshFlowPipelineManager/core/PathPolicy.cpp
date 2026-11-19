#include "PathPolicy.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

namespace MeshFlow {
QString PathPolicy::normalize(const QString& path) {
    if(path.trimmed().isEmpty())return {};
    return QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());
}
namespace {
#ifdef Q_OS_WIN
constexpr Qt::CaseSensitivity PathCase=Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity PathCase=Qt::CaseSensitive;
#endif
}
void PathPolicy::allow(const QString& root) {
    const auto normalized=normalize(root);
    if(normalized.isEmpty())return;
    QMutexLocker lock(&m_mutex);
    if(!m_roots.contains(normalized,PathCase))m_roots<<normalized;
}
void PathPolicy::revokeAll() {QMutexLocker lock(&m_mutex);m_roots.clear();}
QStringList PathPolicy::allowedRoots() const {QMutexLocker lock(&m_mutex);return m_roots;}
bool PathPolicy::isAllowed(const QString& path) const {
    const auto normalized=normalize(path);
    if(normalized.isEmpty())return false;
    QMutexLocker lock(&m_mutex);
    for(const auto& root:m_roots)
        if(normalized.compare(root,PathCase)==0 || normalized.startsWith(root.endsWith('/')?root:root+'/',PathCase))return true;
    return false;
}
QStringList PathPolicy::collectPaths(const QStringList& keys,const QJsonObject& arguments) {
    QStringList paths;
    for(const auto& key:keys) {
        const int bracket=key.indexOf(QLatin1String("[]"));
        if(bracket<0) {
            const auto value=arguments.value(key);
            if(value.isString())paths<<value.toString();
            continue;
        }
        const auto array=arguments.value(key.left(bracket)).toArray();
        QString field=key.mid(bracket+2);
        if(field.startsWith('.'))field.remove(0,1);
        for(const auto& item:array) {
            if(field.isEmpty() && item.isString())paths<<item.toString();
            else if(!field.isEmpty() && item.isObject() && item.toObject().value(field).isString())paths<<item.toObject().value(field).toString();
        }
    }
    return paths;
}
QString PathPolicy::violation(const ToolDescriptor& descriptor,const QJsonObject& arguments) const {
    for(const auto& path:collectPaths(descriptor.pathArguments,arguments))
        if(!path.isEmpty() && !isAllowed(path))
            return QStringLiteral("Path is outside the folders granted in MeshFlow: %1").arg(path);
    return {};
}
}
