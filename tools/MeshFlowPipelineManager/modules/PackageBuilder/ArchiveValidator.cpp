#include "ArchiveValidator.h"
#include "PackageTypes.h"
#include "core/LongPath.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <vector>

#include "mz.h"
#include "mz_os.h"
#include "mz_strm.h"
#include "mz_zip.h"
#include "mz_zip_rw.h"

namespace MeshFlow::Package {
QJsonObject ValidationReport::toJson() const {
    return {{"archive",archive},{"ok",ok},{"cancelled",cancelled},{"file_entries",double(fileEntries)},
            {"folder_entries",double(folderEntries)},{"uncompressed_bytes",double(uncompressedBytes)},
            {"archive_bytes",double(archiveBytes)},{"errors",QJsonArray::fromStringList(errors)},
            {"warnings",QJsonArray::fromStringList(warnings)}};
}

ValidationReport ArchiveValidator::validate(const QString& archivePath,const ValidationExpectations& expect,const std::atomic_bool* cancel) {
    ValidationReport report;
    report.archive=archivePath;
    const QFileInfo archiveInfo(archivePath);
    if(!archiveInfo.isFile()) {report.errors<<QStringLiteral("Archive not found.");return report;}
    report.archiveBytes=archiveInfo.size();

    void* reader=mz_zip_reader_create();
    if(!reader) {report.errors<<QStringLiteral("minizip reader could not be created.");return report;}
    const QByteArray path=longNativePath(archivePath).toUtf8();
    int32_t err=mz_zip_reader_open_file(reader,path.constData());
    if(err!=MZ_OK) {
        report.errors<<QStringLiteral("Archive cannot be opened (minizip error %1).").arg(err);
        mz_zip_reader_delete(&reader);
        return report;
    }
    QSet<QString> seen;
    std::vector<char> buffer(1<<20);
    int temporaryHits=0,structureHits=0;
    err=mz_zip_reader_goto_first_entry(reader);
    while(err==MZ_OK) {
        if(cancel && cancel->load()) {report.cancelled=true;break;}
        mz_zip_file* info=nullptr;
        if(mz_zip_reader_entry_get_info(reader,&info)!=MZ_OK || !info) {report.errors<<QStringLiteral("Unreadable entry header.");break;}
        const QString name=(info->flag & MZ_ZIP_FLAG_UTF8)?QString::fromUtf8(info->filename):QString::fromLocal8Bit(info->filename);
        const bool directory=mz_zip_reader_entry_is_dir(reader)==MZ_OK;
        // Structure and content rules.
        if(name.startsWith('/') || name.contains(QLatin1String("../")) || name.contains('\\') || (name.size()>1 && name.at(1)==':'))
            report.errors<<QStringLiteral("Unsafe entry path: %1").arg(name);
        if(!expect.rootFolder.isEmpty() && !name.startsWith(expect.rootFolder+'/',Qt::CaseInsensitive) && ++structureHits<=5)
            report.errors<<QStringLiteral("Entry outside the package folder: %1").arg(name);
        for(const auto& prefix:expect.forbiddenPrefixes)
            if(name.startsWith(prefix,Qt::CaseInsensitive)) {report.errors<<QStringLiteral("Output folder inside the archive: %1").arg(name);break;}
        const auto parts=name.split('/',Qt::SkipEmptyParts);
        for(int i=0;i<qMin(int(parts.size())-(directory?0:1),2);++i)
            for(const auto& forbidden:expect.forbiddenFolderNames)
                if(parts.at(i).compare(forbidden,Qt::CaseInsensitive)==0) {report.errors<<QStringLiteral("Nested %1 folder inside the archive: %2").arg(forbidden,name);i=2;break;}
        if(directory) {
            ++report.folderEntries;
        } else {
            ++report.fileEntries;
            seen.insert(name);
            const QString fileName=parts.isEmpty()?name:parts.last();
            QString relative=name;
            if(!expect.rootFolder.isEmpty() && relative.startsWith(expect.rootFolder+'/',Qt::CaseInsensitive))relative=relative.mid(expect.rootFolder.size()+1);
            bool excluded=ExclusionRules::isOwnTemporaryFile(fileName) || (expect.temporaryRules && expect.temporaryRules->excludesFile(relative));
            if(!excluded && expect.temporaryRules) {
                const auto folders=relative.split('/',Qt::SkipEmptyParts);
                QString folder;
                for(int i=0;i+1<folders.size() && !excluded;++i) {
                    folder=folder.isEmpty()?folders.at(i):folder+'/'+folders.at(i);
                    excluded=expect.temporaryRules->excludesDirectory(folder);
                }
            }
            if(excluded && ++temporaryHits<=5)
                report.errors<<QStringLiteral("Temporary or excluded file inside the archive: %1").arg(name);
            // Read the entry to the end; closing it verifies the CRC-32.
            err=mz_zip_reader_entry_open(reader);
            if(err!=MZ_OK) {report.errors<<QStringLiteral("Cannot open entry %1 (minizip error %2).").arg(name).arg(err);}
            else {
                qint64 total=0;
                int32_t read=0;
                while((read=mz_zip_reader_entry_read(reader,buffer.data(),int32_t(buffer.size())))>0) {
                    total+=read;
                    if(cancel && cancel->load()) {report.cancelled=true;break;}
                }
                const int32_t closeErr=mz_zip_reader_entry_close(reader);
                if(report.cancelled)break;
                if(read<0)report.errors<<QStringLiteral("Cannot read entry %1 (minizip error %2).").arg(name).arg(read);
                else if(closeErr==MZ_CRC_ERROR)report.errors<<QStringLiteral("CRC mismatch: %1").arg(name);
                else if(closeErr!=MZ_OK)report.errors<<QStringLiteral("Entry %1 failed verification (minizip error %2).").arg(name).arg(closeErr);
                else if(total!=info->uncompressed_size)report.errors<<QStringLiteral("Size mismatch: %1").arg(name);
                report.uncompressedBytes+=total;
            }
        }
        err=mz_zip_reader_goto_next_entry(reader);
    }
    if(!report.cancelled && err!=MZ_OK && err!=MZ_END_OF_LIST)
        report.errors<<QStringLiteral("Central directory is damaged (minizip error %1).").arg(err);
    mz_zip_reader_close(reader);
    mz_zip_reader_delete(&reader);
    if(report.cancelled)return report;

    if(structureHits>5)report.errors<<QStringLiteral("…and %1 more entries outside the package folder.").arg(structureHits-5);
    if(temporaryHits>5)report.errors<<QStringLiteral("…and %1 more temporary files.").arg(temporaryHits-5);
    if(report.fileEntries==0)report.errors<<QStringLiteral("The archive contains no files.");
    if(!expect.expectedEntries.isEmpty()) {
        int missing=0;
        for(const auto& entry:expect.expectedEntries)
            if(!seen.contains(entry) && ++missing<=5)report.errors<<QStringLiteral("Missing in archive: %1").arg(entry);
        if(missing>5)report.errors<<QStringLiteral("…and %1 more missing files.").arg(missing-5);
        if(report.fileEntries!=expect.expectedEntries.size())
            report.errors<<QStringLiteral("Archive holds %1 files, %2 expected.").arg(report.fileEntries).arg(expect.expectedEntries.size());
    }
    if(expect.largeArchiveBytes>0 && report.archiveBytes>expect.largeArchiveBytes)
        report.warnings<<QStringLiteral("Unusually large archive: %1.").arg(formatBytes(report.archiveBytes));
    report.ok=report.errors.isEmpty();
    return report;
}
}
