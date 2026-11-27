#include "PackageScanner.h"
#include "PackagePresets.h"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>

namespace MeshFlow::Package {
namespace {
QString clean(const QString& path) {return path.isEmpty()?QString():QDir::cleanPath(QFileInfo(path).absoluteFilePath());}
}
bool PackageScanner::samePath(const QString& a,const QString& b) {
    return !a.isEmpty() && !b.isEmpty() && clean(a).compare(clean(b),Qt::CaseInsensitive)==0;
}
bool PackageScanner::isInside(const QString& path,const QString& folder) {
    if(path.isEmpty() || folder.isEmpty())return false;
    const QString p=clean(path),f=clean(folder);
    return p.compare(f,Qt::CaseInsensitive)==0 || p.startsWith(f.endsWith('/')?f:f+'/',Qt::CaseInsensitive);
}
QString PackageScanner::defaultOutputDirectory(const QString& projectRoot) {
    return QDir(projectRoot).filePath(QStringLiteral("Output"));
}
namespace {
// Child folder by name, case-insensitive, never through a link.
QString childFolder(const QString& parent,const QString& name) {
    for(const auto& folder:QDir(parent).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDir::Name))
        if(!folder.isSymLink() && !folder.isJunction() && folder.fileName().compare(name,Qt::CaseInsensitive)==0)return clean(folder.absoluteFilePath());
    return {};
}
QString relativeFolder(const QString& root,const QString& relative) {
    QString current=clean(root);
    for(const auto& part:relative.split('/',Qt::SkipEmptyParts)) {
        current=childFolder(current,part);
        if(current.isEmpty())return {};
    }
    return current;
}
}
Layout PackageScanner::detectLayout(const QString& projectRoot) {
    for(const auto* name:{"!Blend","!Unreal","!ZBrush"})
        if(!childFolder(projectRoot,QString::fromLatin1(name)).isEmpty())return Layout::MeshFlow;
    return Layout::Classic;
}
QString PackageScanner::latestExportFolder(const QString& finalProject,const Category& category) {
    if(finalProject.isEmpty() || !category.copiesZip())return {};
    const QRegularExpression stamped(QStringLiteral(R"(^.+_%1_(\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2})$)")
                                         .arg(QRegularExpression::escape(category.latestExport)),QRegularExpression::CaseInsensitiveOption);
    QString best,bestStamp;
    for(const auto& folder:QDir(finalProject).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDir::Name)) {
        if(folder.isSymLink() || folder.isJunction())continue;
        const auto match=stamped.match(folder.fileName());
        if(!match.hasMatch() || match.captured(1)<=bestStamp)continue;  // yyyy-MM-dd_HH-mm-ss sorts as text
        bool hasZip=false;
        for(const auto& file:QDir(folder.absoluteFilePath()).entryInfoList(QDir::Files|QDir::Hidden))
            if(category.acceptsFile(file.fileName())) {hasZip=true;break;}
        if(!hasZip)continue;
        best=clean(folder.absoluteFilePath());
        bestStamp=match.captured(1);
    }
    return best;
}
QString PackageScanner::findCategoryFolder(const QString& projectRoot,const Category& category) {
    const QDir root(projectRoot);
    if(category.copiesZip()) {
        for(const auto& name:category.folderNames)
            if(const auto found=latestExportFolder(relativeFolder(projectRoot,name),category);!found.isEmpty())return found;
        return {};
    }
    const auto folders=root.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDir::Name);
    for(const auto& name:category.folderNames)
        if(const auto found=relativeFolder(projectRoot,name);!found.isEmpty())return found;
    if(category.key==QLatin1String("Unreal")) {
        // No "Unreal" folder: accept a root folder that holds a .uproject.
        for(const auto& folder:folders)
            if(!folder.isSymLink() && !QDir(folder.absoluteFilePath()).entryList({"*.uproject"},QDir::Files).isEmpty())return clean(folder.absoluteFilePath());
    }
    return {};
}
ExclusionRules PackageScanner::rulesFor(const QString& categoryKey,const QString& categoryFolder,const BuildSettings& settings) {
    ExclusionRules rules(settings.exclusions,settings.excludeTemporaryFiles);
    if(categoryKey.compare(QLatin1String("Unreal"),Qt::CaseInsensitive)==0)rules.protectUnrealProjects(categoryFolder);
    return rules;
}
CollectResult PackageScanner::collectFiles(const QString& categoryFolder,const QString& categoryKey,
                                           const BuildSettings& settings,const std::atomic_bool* cancel) {
    CollectResult result;
    const QString root=clean(categoryFolder);
    const auto rules=rulesFor(categoryKey,root,settings);
    const Category* owner=category(categoryKey);
    const QString output=settings.outputDirectory.isEmpty()?defaultOutputDirectory(settings.projectRoot):settings.outputDirectory;
    QStringList pending{QString()};
    while(!pending.isEmpty()) {
        if(cancel && cancel->load()) {result.cancelled=true;return result;}
        const QString relativeDir=pending.takeLast();
        const QDir dir(relativeDir.isEmpty()?root:root+'/'+relativeDir);
        if(!dir.exists()) {result.skipped<<QStringLiteral("Cannot read folder: %1").arg(QDir::toNativeSeparators(dir.absolutePath()));continue;}
        const auto entries=dir.entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System,QDir::Name|QDir::DirsFirst);
        if(entries.isEmpty() && !relativeDir.isEmpty())result.emptyFolders<<relativeDir;
        QStringList subdirs;
        for(const auto& info:entries) {
            const QString relative=relativeDir.isEmpty()?info.fileName():relativeDir+'/'+info.fileName();
            if(info.isSymLink() || info.isJunction()) {
                result.skipped<<QStringLiteral("Skipped link: %1").arg(relative);
                ++result.excludedCount;
                continue;
            }
            if(info.isDir()) {
                if(owner && owner->copiesZip())continue;  // only the export's own ZIP, not its unpacked folders
                // The output folder may sit inside a category folder; archives never contain it.
                if(isInside(info.absoluteFilePath(),output) || rules.excludesDirectory(relative)) {++result.excludedCount;continue;}
                subdirs<<relative;
                continue;
            }
            if(rules.excludesFile(relative) || isInside(info.absoluteFilePath(),output)) {++result.excludedCount;continue;}
            // Categories sharing a folder (!Blend: lowpoly / Generated highpoly) take only their files.
            if(owner && !owner->acceptsFile(info.fileName())) {++result.otherCategoryCount;continue;}
            result.files<<FileEntry{clean(info.absoluteFilePath()),relative,info.size()};
        }
        // Depth-first in name order: pushed reversed so the first name is visited first.
        for(auto it=subdirs.crbegin();it!=subdirs.crend();++it)pending<<*it;
    }
    return result;
}
ScanResult PackageScanner::scan(const BuildSettings& input,const QMap<QString,QString>& overrides,
                                const std::optional<QStringList>& includeCategories,const std::atomic_bool* cancel) {
    ScanResult result;
    BuildSettings settings=input;
    result.projectRoot=clean(settings.projectRoot);
    settings.projectRoot=result.projectRoot;
    result.projectName=QFileInfo(result.projectRoot).fileName();
    if(settings.outputDirectory.isEmpty())settings.outputDirectory=defaultOutputDirectory(result.projectRoot);
    if(!QFileInfo(result.projectRoot).isDir()) {
        result.warnings<<QStringLiteral("Project folder does not exist: %1").arg(QDir::toNativeSeparators(result.projectRoot));
        return result;
    }
    result.layout=detectLayout(result.projectRoot);
    if(result.layout==Layout::MeshFlow)describePackFolders(result);
    for(const auto& category:categories(result.layout)) {
        DetectedPackage package;
        package.category=category.key;
        const auto override=overrides.value(category.key);
        package.manual=!override.isEmpty();
        package.sourceFolder=package.manual?clean(override):findCategoryFolder(result.projectRoot,category);
        if(package.sourceFolder.isEmpty()) {
            package.status=QStringLiteral("Not found");
            result.packages<<package;
            continue;
        }
        if(!QFileInfo(package.sourceFolder).isDir()) {
            package.status=QStringLiteral("Missing folder");
            package.warnings<<QStringLiteral("Folder does not exist: %1").arg(QDir::toNativeSeparators(package.sourceFolder));
            result.packages<<package;
            continue;
        }
        if(isInside(package.sourceFolder,settings.outputDirectory)) {
            package.status=QStringLiteral("Inside output");
            package.warnings<<QStringLiteral("The source folder is inside the output folder and cannot be packed.");
            result.packages<<package;
            continue;
        }
        package.found=true;
        const auto files=collectFiles(package.sourceFolder,category.key,settings,cancel);
        if(files.cancelled)return result;
        package.fileCount=files.files.size();
        package.excludedCount=files.excludedCount;
        bool hasSignature=false,hasTexture=false;
        const auto textures=textureSuffixes();
        for(const auto& file:files.files) {
            package.totalBytes+=file.size;
            const QString lower=file.relativePath.toLower();
            for(const auto& suffix:category.signatureSuffixes)if(lower.endsWith(suffix)){hasSignature=true;break;}
            if(category.expectsTextures)for(const auto& suffix:textures)if(lower.endsWith(suffix)){hasTexture=true;break;}
        }
        // Older packs have no sculpting set: that is not a problem to report.
        const bool optional=category.key==QLatin1String("Blend_Resculpt");
        if(package.fileCount==0 && optional) {
            package.found=false;
            package.status=QStringLiteral("Not found");
        } else if(package.fileCount==0) {
            package.status=QStringLiteral("Empty");
            package.warnings<<QStringLiteral("No files to pack after exclusions.");
        } else {
            package.status=QStringLiteral("Ready");
            if(!hasSignature)package.warnings<<QStringLiteral("No %1 files found.").arg(category.signatureLabel);
            if(category.expectsTextures && !hasTexture)package.warnings<<QStringLiteral("No texture images found (not an error).");
            if(category.copiesZip()) {
                if(package.fileCount>1)package.warnings<<QStringLiteral("%1 ZIPs match %2; only one is expected.").arg(package.fileCount).arg(category.signatureLabel);
                result.notes<<QStringLiteral("%1: newest export %2 (%3) is copied as it is.")
                    .arg(category.title,QFileInfo(package.sourceFolder).fileName(),files.files.isEmpty()?QString():files.files.first().relativePath);
            }
            for(const auto& info:category.infoFiles) {
                if(QFileInfo(QDir(package.sourceFolder).filePath(info)).isFile())
                    result.notes<<QStringLiteral("%1: %2 is copied to the output.").arg(category.title,info);
                else if(result.layout==Layout::MeshFlow)
                    package.warnings<<QStringLiteral("%1 not found; it will not be copied to the output.").arg(info);
            }
            if(package.totalBytes>settings.largeArchiveBytes)
                package.warnings<<QStringLiteral("Unusually large: %1 before compression.").arg(formatBytes(package.totalBytes));
        }
        package.include=package.fileCount>0 && (!includeCategories || includeCategories->contains(category.key,Qt::CaseInsensitive));
        result.packages<<package;
    }
    QStringList missing;
    for(const auto& p:result.packages)if(!p.found && p.category!=QLatin1String("Blend_Resculpt"))missing<<p.category;
    if(!missing.isEmpty())result.warnings<<QStringLiteral("Categories not found: %1").arg(missing.join(", "));
    return result;
}

void PackageScanner::describePackFolders(ScanResult& result) {
    const QString root=result.projectRoot;
    const auto pathOf=[&root](const QString& path){return QDir(root).relativeFilePath(path);};
    for(const auto& folder:QDir(root).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDir::Name)) {
        const QString name=folder.fileName();
        if(!name.startsWith('!'))continue;
        if(skippedPackFolders().contains(name,Qt::CaseInsensitive))
            result.notes<<QStringLiteral("%1 is skipped.").arg(name);
        else if(name.compare(QLatin1String("!Blend"),Qt::CaseInsensitive)!=0 && name.compare(QLatin1String("!Unreal"),Qt::CaseInsensitive)!=0
                && name.compare(QLatin1String("!ZBrush"),Qt::CaseInsensitive)!=0)
            result.warnings<<QStringLiteral("%1 is not a known pack folder and is not packed.").arg(name);
    }
    // Only !Unreal/FBX, !Unreal/GLB, !Unreal/GLTF, !Unreal/FinalProject (newest exports) and !ZBrush/ZTL are used.
    const QList<QPair<QString,QStringList>> partial={{"!Unreal",{"FBX","GLB","GLTF","FinalProject"}},{"!ZBrush",{"ZTL","Mesh"}}};
    for(const auto& [folderName,packed]:partial) {
        const QString folder=childFolder(root,folderName);
        if(folder.isEmpty())continue;
        QStringList left;
        for(const auto& entry:QDir(folder).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden,QDir::DirsFirst|QDir::Name))
            if(!packed.contains(entry.fileName(),Qt::CaseInsensitive))left<<entry.fileName()+(entry.isDir()?QStringLiteral("/"):QString());
        if(!left.isEmpty())
            result.notes<<QStringLiteral("Not packed from %1: %2").arg(folderName,left.join(", "));
    }
    const QString mesh=childFolder(childFolder(root,QStringLiteral("!ZBrush")),QStringLiteral("Mesh"));
    if(!mesh.isEmpty() && !childFolder(root,QStringLiteral("!ZBrush")).isEmpty()) {
        result.meshTempFolder=mesh;
        QDirIterator it(mesh,QDir::Files|QDir::Hidden|QDir::System|QDir::NoSymLinks,QDirIterator::Subdirectories);
        while(it.hasNext()) {it.next();result.meshTempBytes+=it.fileInfo().size();++result.meshTempFiles;}
        result.notes<<QStringLiteral("%1 is the temporary ZTL export folder (%2 files, %3); it is never packed and can be cleared after the build.")
            .arg(pathOf(mesh)).arg(result.meshTempFiles).arg(formatBytes(result.meshTempBytes));
    }
}
}
