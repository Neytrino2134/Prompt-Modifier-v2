#include "PackageBuildJob.h"
#include "PackageScanner.h"
#include "ZipArchiveWriter.h"
#include "core/LongPath.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRandomGenerator>
#include <QSet>
#include <filesystem>

namespace MeshFlow::Package {
QJsonObject ArchiveOutcome::toJson() const {
    return {{"category",category},{"archive",archivePath},{"status",status},{"files",double(files)},
            {"source_bytes",double(sourceBytes)},{"archive_bytes",double(archiveBytes)},
            {"warnings",QJsonArray::fromStringList(warnings)},{"errors",QJsonArray::fromStringList(errors)},
            {"validation",validation},{"info_files",QJsonArray::fromStringList(infoFiles)}};
}
int BuildOutcome::built() const {int n=0;for(const auto& a:archives)n+=a.status==QLatin1String("Built");return n;}
int BuildOutcome::failed() const {int n=0;for(const auto& a:archives)n+=a.status==QLatin1String("Failed") || a.status==QLatin1String("Skipped");return n;}
QJsonObject BuildOutcome::toJson() const {
    QJsonArray list;
    for(const auto& a:archives)list.append(a.toJson());
    return {{"archives",list},{"built",built()},{"failed",failed()},{"cancelled",cancelled},{"errors",QJsonArray::fromStringList(errors)}};
}

namespace {
struct PreparedPackage {
    PackageSource source;
    CollectResult collected;
    qint64 bytes=0;
    QString archivePath;
};
bool removeOwnPartial(const QString& path) {
    // Only ever called with a path this job generated (random token + .meshflow-partial).
    if(!ExclusionRules::isOwnTemporaryFile(path))return false;
    return !QFileInfo::exists(path) || QFile::remove(path);
}
bool moveIntoPlace(const QString& from,const QString& to,QString* error) {
    std::error_code ec;
    std::filesystem::rename(fsPath(from),fsPath(to),ec); // replaces an existing file atomically on NTFS
    if(ec) {*error=QString::fromLocal8Bit(ec.message().c_str());return false;}
    return true;
}
// Copies the category's info files (MeshInfo_*.json, ProjectInfo*.json) from its source folder to
// the output folder as <full package name>_<file> (Pack_01_Desert_Rocks_MeshInfo_FBX.json):
// through a partial file, size-checked, then moved into place.
void copyInfoFiles(const Category& category,const QString& sourceFolder,const BuildSettings& settings,
                   bool warnMissing,ArchiveOutcome& archive,ToolContext& context) {
    for(const auto& sourceName:category.infoFiles) {
        const QFileInfo source(QDir(sourceFolder).filePath(sourceName));
        const QString name=infoFileName(settings,sourceName);
        const QString target=QDir(settings.outputDirectory).filePath(name);
        if(!source.isFile()) {
            if(warnMissing) {
                const QString text=QStringLiteral("%1 not found in %2; it is not copied to the output.").arg(sourceName,QDir::toNativeSeparators(sourceFolder));
                archive.warnings<<text;
                context.warning(QStringLiteral("%1: %2").arg(category.key,text));
            }
            continue;
        }
        if(QFileInfo::exists(target) && !settings.overwriteExisting) {
            const QString text=QStringLiteral("%1 already exists in the output; enable Overwrite Existing to replace it.").arg(name);
            archive.warnings<<text;
            context.warning(QStringLiteral("%1: %2").arg(category.key,text));
            continue;
        }
        const QString partial=target+'.'+QString::number(QRandomGenerator::global()->generate64(),36)+ExclusionRules::temporarySuffix();
        QString error;
        if(!QFile::copy(source.absoluteFilePath(),partial))error=QStringLiteral("cannot copy the file");
        else if(QFileInfo(partial).size()!=source.size())error=QStringLiteral("copied size differs from the source");
        else if(!moveIntoPlace(partial,target,&error))error=QStringLiteral("cannot move the file into place: %1").arg(error);
        if(!error.isEmpty()) {
            removeOwnPartial(partial);
            const QString text=QStringLiteral("%1: %2.").arg(name,error);
            archive.warnings<<text;
            context.warning(QStringLiteral("%1: %2").arg(category.key,text));
            continue;
        }
        archive.infoFiles<<target;
        context.info(QStringLiteral("Copied %1 as %2 from %3").arg(sourceName,name,QDir::toNativeSeparators(sourceFolder)));
    }
}
}

BuildOutcome PackageBuildJob::run(const BuildSettings& input,const QList<PackageSource>& packages,ToolContext& context) {
    BuildOutcome outcome;
    BuildSettings settings=input;
    settings.projectRoot=QDir::cleanPath(QFileInfo(settings.projectRoot).absoluteFilePath());
    if(settings.outputDirectory.trimmed().isEmpty())settings.outputDirectory=PackageScanner::defaultOutputDirectory(settings.projectRoot);
    settings.outputDirectory=QDir::cleanPath(QFileInfo(settings.outputDirectory).absoluteFilePath());
    if(settings.packageName.trimmed().isEmpty()) {
        // Default name from the folder: "01_Desert_Rocks" gives index 01 and name Desert_Rocks.
        const auto parts=splitFolderName(QFileInfo(settings.projectRoot).fileName());
        settings.packageName=parts.name;
        if(settings.packageIndex.trimmed().isEmpty())settings.packageIndex=parts.index;
    }

    if(packages.isEmpty()) {outcome.errors<<QStringLiteral("No packages selected.");return outcome;}
    if(!QDir().mkpath(settings.outputDirectory)) {
        outcome.errors<<QStringLiteral("Cannot create the output folder %1.").arg(QDir::toNativeSeparators(settings.outputDirectory));
        return outcome;
    }

    // 1. Resolve names and collect files of every package (also gives the progress total).
    QList<PreparedPackage> prepared;
    QSet<QString> names;
    qint64 totalBytes=0,totalFiles=0;
    for(const auto& source:packages) {
        if(context.isCancelled()) {outcome.cancelled=true;return outcome;}
        PreparedPackage item;
        item.source=source;
        ArchiveOutcome archive;
        archive.category=source.category;
        const auto* category=Package::category(source.category);
        // A copied UE project ZIP keeps its engine version: ..._Project_5_8.zip -> <pack>_UE_Project_5_8.zip.
        const QString name=archiveNameFor(settings,source.category,source.sourceFolder);
        item.archivePath=QDir(settings.outputDirectory).filePath(name);
        archive.archivePath=item.archivePath;
        auto skip=[&](const QString& reason,const QString& status=QStringLiteral("Failed")){
            archive.status=status;archive.errors<<reason;outcome.archives<<archive;
            context.error(QStringLiteral("%1: %2").arg(source.category,reason));
        };
        if(!category) {skip(QStringLiteral("Unknown package type."));continue;}
        if(!QFileInfo(source.sourceFolder).isDir()) {skip(QStringLiteral("Source folder not found: %1").arg(QDir::toNativeSeparators(source.sourceFolder)));continue;}
        if(PackageScanner::isInside(source.sourceFolder,settings.outputDirectory)) {skip(QStringLiteral("Source folder is inside the output folder."));continue;}
        if(names.contains(name.toLower())) {skip(QStringLiteral("Archive name %1 is used by another package; add {format} to the name template.").arg(name));continue;}
        names.insert(name.toLower());
        if(QFileInfo::exists(item.archivePath) && !settings.overwriteExisting) {
            skip(QStringLiteral("%1 already exists; enable Overwrite Existing to replace it.").arg(name),QStringLiteral("Skipped"));
            continue;
        }
        item.collected=PackageScanner::collectFiles(source.sourceFolder,category->key,settings,context.cancelFlag);
        if(item.collected.cancelled) {outcome.cancelled=true;return outcome;}
        for(const auto& note:item.collected.skipped)context.warning(QStringLiteral("%1: %2").arg(source.category,note));
        if(item.collected.files.isEmpty()) {skip(QStringLiteral("No files to pack after exclusions."));continue;}
        if(category->copiesZip() && item.collected.files.size()!=1) {
            skip(QStringLiteral("%1 ZIPs match %2 in %3; exactly one is expected.").arg(item.collected.files.size())
                     .arg(category->signatureLabel,QDir::toNativeSeparators(source.sourceFolder)));
            continue;
        }
        for(const auto& f:item.collected.files)item.bytes+=f.size;
        totalBytes+=item.bytes;
        totalFiles+=item.collected.files.size();
        prepared<<item;
    }

    // 2. Write, validate and publish each archive.
    qint64 doneBytes=0,doneFiles=0;
    // A missing info file is a warning in the MeshFlow pack only; classic projects rarely have them.
    const bool meshflowPack=PackageScanner::detectLayout(settings.projectRoot)==Layout::MeshFlow;
    for(const auto& item:prepared) {
        ArchiveOutcome archive;
        archive.category=item.source.category;
        archive.archivePath=item.archivePath;
        archive.files=item.collected.files.size();
        archive.sourceBytes=item.bytes;
        const QString archiveFile=QFileInfo(item.archivePath).fileName();
        if(context.isCancelled()) {outcome.cancelled=true;break;}
        const auto* category=Package::category(item.source.category);
        const bool copy=category && category->copiesZip();
        const auto reportProgress=[&]{
            ToolProgress p;
            p.overall=totalBytes>0?double(doneBytes)/double(totalBytes):double(doneFiles)/double(qMax<qint64>(1,totalFiles));
            p.current=archiveFile;p.filesDone=doneFiles;p.filesTotal=totalFiles;p.bytesDone=doneBytes;p.bytesTotal=totalBytes;
            context.progress(p);
        };

        const QString rootFolder=!copy && settings.preserveFolderStructure?QFileInfo(item.source.sourceFolder).fileName():QString();
        const QString prefix=rootFolder.isEmpty()?QString():rootFolder+'/';
        const QString token=QString::number(QRandomGenerator::global()->generate64(),36);
        const QString partial=item.archivePath+'.'+token+ExclusionRules::temporarySuffix();
        QStringList expected;

        if(copy) {
            // A ready-made export ZIP: copied byte for byte, then verified like a built archive.
            const auto& file=item.collected.files.first();
            context.info(QStringLiteral("Copying %1 from %2 — %3").arg(archiveFile,QDir::toNativeSeparators(file.absolutePath),formatBytes(item.bytes)));
            QString copyError;
            bool cancelled=false;
            QFile in(file.absolutePath),out(partial);
            if(!in.open(QIODevice::ReadOnly))copyError=in.errorString();
            else if(!out.open(QIODevice::WriteOnly|QIODevice::NewOnly))copyError=out.errorString();
            else {
                QByteArray buffer(4<<20,Qt::Uninitialized);
                qint64 read=0;
                while((read=in.read(buffer.data(),buffer.size()))>0) {
                    if(context.isCancelled()) {cancelled=true;break;}
                    if(out.write(buffer.constData(),read)!=read) {copyError=out.errorString();break;}
                    doneBytes+=read;
                    reportProgress();
                }
                if(read<0)copyError=in.errorString();
                if(copyError.isEmpty() && !cancelled && !out.flush())copyError=out.errorString();
                out.close();
            }
            if(cancelled) {
                removeOwnPartial(partial);
                archive.status=QStringLiteral("Cancelled");
                outcome.archives<<archive;
                outcome.cancelled=true;
                context.warning(QStringLiteral("%1 cancelled; partial file removed.").arg(archiveFile));
                break;
            }
            if(copyError.isEmpty() && QFileInfo(partial).size()!=file.size)copyError=QStringLiteral("Copied size differs from the source.");
            if(!copyError.isEmpty()) {
                removeOwnPartial(partial);
                archive.status=QStringLiteral("Failed");
                archive.errors<<copyError;
                outcome.archives<<archive;
                context.error(QStringLiteral("%1: %2").arg(archiveFile,copyError));
                continue;
            }
            ++doneFiles;
            reportProgress();
        } else {
            context.info(QStringLiteral("Building %1 — %2 files, %3").arg(archiveFile).arg(archive.files).arg(formatBytes(item.bytes)));
            ZipArchiveWriter writer;
            bool ok=writer.open(partial,settings.compressionLevel);
            if(ok && !prefix.isEmpty())ok=writer.addDirectory(rootFolder);
            for(const auto& folder:item.collected.emptyFolders) {if(!ok)break;ok=writer.addDirectory(prefix+folder);}
            for(const auto& file:item.collected.files) {
                if(!ok)break;
                const QString entry=prefix+file.relativePath;
                ok=writer.addFile(file.absolutePath,entry,context.cancelFlag,[&](qint64 bytes){
                    doneBytes+=bytes;
                    reportProgress();
                });
                if(ok) {
                    expected<<entry;
                    ++doneFiles;
                    reportProgress();
                }
            }
            const bool closed=writer.close();
            if(writer.wasCancelled() || context.isCancelled()) {
                removeOwnPartial(partial);
                archive.status=QStringLiteral("Cancelled");
                outcome.archives<<archive;
                outcome.cancelled=true;
                context.warning(QStringLiteral("%1 cancelled; partial file removed.").arg(archiveFile));
                break;
            }
            if(!ok || !closed) {
                removeOwnPartial(partial);
                archive.status=QStringLiteral("Failed");
                archive.errors<<writer.errorString();
                outcome.archives<<archive;
                context.error(QStringLiteral("%1: %2").arg(archiveFile,writer.errorString()));
                continue;
            }
        }

        context.info(QStringLiteral("Validating %1").arg(archiveFile));
        ValidationExpectations expect;
        expect.expectedEntries=expected;
        expect.rootFolder=rootFolder;
        // A copied export is checked for integrity only: its own content rules are the exporter's.
        if(!copy)expect.temporaryRules=PackageScanner::rulesFor(archive.category,item.source.sourceFolder,settings);
        expect.largeArchiveBytes=settings.largeArchiveBytes;
        if(!copy && PackageScanner::isInside(settings.outputDirectory,item.source.sourceFolder)) {
            const QString relativeOutput=QDir(item.source.sourceFolder).relativeFilePath(settings.outputDirectory);
            expect.forbiddenPrefixes<<prefix+relativeOutput+'/';
        }
        const auto report=ArchiveValidator::validate(partial,expect,context.cancelFlag);
        archive.validation=report.toJson();
        archive.archiveBytes=report.archiveBytes;
        archive.warnings<<report.warnings;
        if(report.cancelled || context.isCancelled()) {
            removeOwnPartial(partial);
            archive.status=QStringLiteral("Cancelled");
            outcome.archives<<archive;
            outcome.cancelled=true;
            break;
        }
        if(!report.ok) {
            removeOwnPartial(partial);
            archive.status=QStringLiteral("Failed");
            archive.errors<<report.errors;
            outcome.archives<<archive;
            for(const auto& e:report.errors)context.error(QStringLiteral("%1: %2").arg(archiveFile,e));
            continue;
        }
        // Re-check right before publishing: an archive may have appeared meanwhile.
        if(QFileInfo::exists(item.archivePath) && !settings.overwriteExisting) {
            removeOwnPartial(partial);
            archive.status=QStringLiteral("Skipped");
            archive.errors<<QStringLiteral("%1 already exists; enable Overwrite Existing to replace it.").arg(archiveFile);
            outcome.archives<<archive;
            context.error(archive.errors.last());
            continue;
        }
        QString moveError;
        if(!moveIntoPlace(partial,item.archivePath,&moveError)) {
            removeOwnPartial(partial);
            archive.status=QStringLiteral("Failed");
            archive.errors<<QStringLiteral("Cannot move the archive into place: %1").arg(moveError);
            outcome.archives<<archive;
            context.error(QStringLiteral("%1: %2").arg(archiveFile,archive.errors.last()));
            continue;
        }
        archive.status=QStringLiteral("Built");
        if(category)copyInfoFiles(*category,item.source.sourceFolder,settings,meshflowPack,archive,context);
        for(const auto& w:archive.warnings)context.warning(QStringLiteral("%1: %2").arg(archiveFile,w));
        context.info(QStringLiteral("%1 ready — %2, %3 files verified").arg(archiveFile,formatBytes(archive.archiveBytes)).arg(report.fileEntries));
        outcome.archives<<archive;
    }
    if(!outcome.cancelled) {
        ToolProgress p;p.overall=1;p.filesDone=doneFiles;p.filesTotal=totalFiles;p.bytesDone=doneBytes;p.bytesTotal=totalBytes;
        context.progress(p);
    }
    return outcome;
}
}
