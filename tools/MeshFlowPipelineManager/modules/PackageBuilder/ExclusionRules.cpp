#include "ExclusionRules.h"
#include <QDir>
#include <QFileInfo>

namespace MeshFlow::Package {
namespace {
QString key(const QString& path) {return QDir::cleanPath(path).toLower();}
}
ExclusionRules::ExclusionRules(const QStringList& patterns,bool enabled) {
    if(!enabled)return;
    for(QString pattern:patterns) {
        pattern=pattern.trimmed();
        pattern.replace('\\','/');
        if(pattern.isEmpty() || pattern.startsWith('#'))continue;
        m_patterns<<pattern;
        Rule rule;
        if(pattern.endsWith('/')) {rule.directoryOnly=true;pattern.chop(1);}
        while(pattern.startsWith('/'))pattern.remove(0,1);
        if(pattern.isEmpty())continue;
        rule.matchPath=pattern.contains('/');
        const QString regex=QRegularExpression::wildcardToRegularExpression(pattern,QRegularExpression::UnanchoredWildcardConversion);
        rule.expression=QRegularExpression(QStringLiteral("\\A(?:%1)\\z").arg(regex),QRegularExpression::CaseInsensitiveOption);
        m_rules<<rule;
    }
}
void ExclusionRules::addProtectedTree(const QString& relativePath) {m_protectedTrees.insert(key(relativePath));}
void ExclusionRules::addProtectedPath(const QString& relativePath) {m_protectedPaths.insert(key(relativePath));}
void ExclusionRules::protectUnrealProjects(const QString& categoryRoot) {
    m_directoriesOnly=true;
    const QDir root(categoryRoot);
    QStringList candidates{QString()};
    for(const auto& sub:root.entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden))candidates<<sub;
    for(const auto& relativeDir:candidates) {
        const QDir dir(relativeDir.isEmpty()?root.absolutePath():root.filePath(relativeDir));
        const auto projects=dir.entryList({"*.uproject"},QDir::Files|QDir::Hidden);
        if(projects.isEmpty())continue;
        const QString prefix=relativeDir.isEmpty()?QString():relativeDir+'/';
        for(const auto& project:projects)addProtectedTree(prefix+project);
        for(const auto* folder:{"Content","Config","Source"})addProtectedTree(prefix+QLatin1String(folder));
        addProtectedPath(prefix+QStringLiteral("Plugins"));
    }
}
bool ExclusionRules::isProtected(const QString& relativePath) const {
    const QString path=key(relativePath);
    if(m_protectedPaths.contains(path))return true;
    for(const auto& tree:m_protectedTrees)
        if(path==tree || path.startsWith(tree+'/'))return true;
    return false;
}
bool ExclusionRules::matches(const QString& relativePath,bool directory) const {
    const QString path=QDir::cleanPath(relativePath);
    const QString name=path.section('/',-1);
    for(const auto& rule:m_rules) {
        if(rule.directoryOnly && !directory)continue;
        if(m_directoriesOnly && !(rule.directoryOnly && directory))continue;
        if(rule.expression.match(rule.matchPath?path:name).hasMatch())return true;
    }
    return false;
}
bool ExclusionRules::excludesDirectory(const QString& relativePath) const {
    if(isProtected(relativePath))return false;
    return matches(relativePath,true);
}
bool ExclusionRules::excludesFile(const QString& relativePath) const {
    if(isOwnTemporaryFile(relativePath.section('/',-1)))return true;
    if(isProtected(relativePath))return false;
    return matches(relativePath,false);
}
QString ExclusionRules::temporarySuffix() {return QStringLiteral(".meshflow-partial");}
bool ExclusionRules::isOwnTemporaryFile(const QString& fileName) {
    return fileName.endsWith(temporarySuffix(),Qt::CaseInsensitive);
}
}
