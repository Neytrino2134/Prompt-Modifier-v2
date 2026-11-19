#pragma once
#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace MeshFlow::Package {
// User-editable exclusion list, one pattern per line:
//   "Saved/"     directory with this name at any depth   ("Unreal/Saved/" matches a relative path)
//   "*.blend1"   file (or directory) whose name matches the glob
//   "# ..."      comment
// Paths are relative to the category folder with '/' separators, compared case-insensitively.
//
// Unreal projects (protectUnrealProjects): only directory rules apply, so generated
// folders (Saved, Intermediate, DerivedDataCache) go while project files stay. The
// .uproject file and the Content, Config and Source trees are never touched; the
// Plugins folder itself is kept and inside it only generated folders are dropped, so
// plugin binaries stay.
class ExclusionRules {
public:
    ExclusionRules()=default;
    ExclusionRules(const QStringList& patterns,bool enabled=true);
    void setDirectoriesOnly(bool value) {m_directoriesOnly=value;}
    // For every .uproject in categoryRoot or one level below it.
    void protectUnrealProjects(const QString& categoryRoot);
    void addProtectedTree(const QString& relativePath);   // the path and everything inside
    void addProtectedPath(const QString& relativePath);   // the path itself only
    bool isProtected(const QString& relativePath) const;
    bool excludesDirectory(const QString& relativePath) const;
    bool excludesFile(const QString& relativePath) const;
    QStringList patterns() const {return m_patterns;}
    // Partial archives written by MeshFlow itself; never packed, never left behind.
    static bool isOwnTemporaryFile(const QString& fileName);
    static QString temporarySuffix();
private:
    struct Rule {QRegularExpression expression;bool directoryOnly=false;bool matchPath=false;};
    bool matches(const QString& relativePath,bool directory) const;
    QStringList m_patterns;
    QList<Rule> m_rules;
    QSet<QString> m_protectedTrees;
    QSet<QString> m_protectedPaths;
    bool m_directoriesOnly=false;
};
}
