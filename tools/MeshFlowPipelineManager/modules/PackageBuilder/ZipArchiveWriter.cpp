#include "ZipArchiveWriter.h"
#include "core/LongPath.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <cstring>
#include <vector>

#include "mz.h"
#include "mz_os.h"
#include "mz_strm.h"
#include "mz_zip.h"
#include "mz_zip_rw.h"

namespace MeshFlow::Package {
ZipArchiveWriter::ZipArchiveWriter() {m_handle=mz_zip_writer_create();}
ZipArchiveWriter::~ZipArchiveWriter() {
    if(m_open)close();
    if(m_handle)mz_zip_writer_delete(&m_handle);
}
bool ZipArchiveWriter::open(const QString& archivePath,int compressionLevel) {
    if(!m_handle) {m_error=QStringLiteral("minizip writer could not be created");return false;}
    m_level=qBound(0,compressionLevel,9);
    mz_zip_writer_set_compress_method(m_handle,m_level==0?MZ_COMPRESS_METHOD_STORE:MZ_COMPRESS_METHOD_DEFLATE);
    mz_zip_writer_set_compress_level(m_handle,int16_t(m_level==0?0:m_level));
    const QByteArray path=longNativePath(archivePath).toUtf8();
    const int32_t err=mz_zip_writer_open_file(m_handle,path.constData(),0,0);
    if(err!=MZ_OK) {m_error=QStringLiteral("Cannot create archive %1 (minizip error %2)").arg(archivePath).arg(err);return false;}
    m_open=true;
    return true;
}
bool ZipArchiveWriter::addDirectory(const QString& entryName) {
    if(!m_open)return false;
    QByteArray name=entryName.toUtf8();
    if(!name.endsWith('/'))name+='/';
    mz_zip_file info;
    std::memset(&info,0,sizeof(info));
    info.version_madeby=MZ_VERSION_MADEBY;
    info.flag=MZ_ZIP_FLAG_UTF8;
    info.compression_method=MZ_COMPRESS_METHOD_STORE;
    info.modified_date=time(nullptr);
    info.filename=name.constData();
    info.zip64=MZ_ZIP64_AUTO;
    info.external_fa=0x10; // FILE_ATTRIBUTE_DIRECTORY
    int32_t err=mz_zip_writer_entry_open(m_handle,&info);
    if(err==MZ_OK)err=mz_zip_writer_entry_close(m_handle);
    if(err!=MZ_OK) {m_error=QStringLiteral("Cannot add folder %1 (minizip error %2)").arg(entryName).arg(err);return false;}
    return true;
}
bool ZipArchiveWriter::addFile(const QString& sourcePath,const QString& entryName,const std::atomic_bool* cancel,
                               const std::function<void(qint64)>& onBytes) {
    if(!m_open)return false;
    QFile source(sourcePath);
    if(!source.open(QIODevice::ReadOnly)) {m_error=QStringLiteral("Cannot read %1: %2").arg(sourcePath,source.errorString());return false;}
    const QFileInfo fileInfo(sourcePath);
    const QByteArray name=entryName.toUtf8();
    mz_zip_file info;
    std::memset(&info,0,sizeof(info));
    info.version_madeby=MZ_VERSION_MADEBY;
    info.flag=MZ_ZIP_FLAG_UTF8;
    info.compression_method=m_level==0?MZ_COMPRESS_METHOD_STORE:MZ_COMPRESS_METHOD_DEFLATE;
    info.modified_date=time_t(fileInfo.lastModified().toSecsSinceEpoch());
    info.creation_date=time_t(fileInfo.birthTime().isValid()?fileInfo.birthTime().toSecsSinceEpoch():info.modified_date);
    info.filename=name.constData();
    info.uncompressed_size=source.size();
    info.zip64=MZ_ZIP64_AUTO;
    int32_t err=mz_zip_writer_entry_open(m_handle,&info);
    if(err!=MZ_OK) {m_error=QStringLiteral("Cannot add %1 (minizip error %2)").arg(entryName).arg(err);return false;}
    std::vector<char> buffer(1<<20);
    bool ok=true;
    while(true) {
        if(cancel && cancel->load()) {m_cancelled=true;ok=false;m_error=QStringLiteral("Cancelled");break;}
        const qint64 read=source.read(buffer.data(),qint64(buffer.size()));
        if(read<0) {m_error=QStringLiteral("Read error in %1: %2").arg(sourcePath,source.errorString());ok=false;break;}
        if(read==0)break;
        const int32_t written=mz_zip_writer_entry_write(m_handle,buffer.data(),int32_t(read));
        if(written!=int32_t(read)) {m_error=QStringLiteral("Write error while adding %1 (minizip error %2)").arg(entryName).arg(written);ok=false;break;}
        if(onBytes)onBytes(read);
    }
    err=mz_zip_writer_entry_close(m_handle);
    if(ok && err!=MZ_OK) {m_error=QStringLiteral("Cannot finish %1 (minizip error %2)").arg(entryName).arg(err);ok=false;}
    return ok;
}
bool ZipArchiveWriter::close() {
    if(!m_open)return true;
    m_open=false;
    const int32_t err=mz_zip_writer_close(m_handle);
    if(err!=MZ_OK) {if(m_error.isEmpty())m_error=QStringLiteral("Cannot finalize archive (minizip error %1)").arg(err);return false;}
    return true;
}
}
