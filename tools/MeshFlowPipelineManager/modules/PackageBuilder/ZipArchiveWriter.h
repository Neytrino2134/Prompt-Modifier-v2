#pragma once
#include <QString>
#include <atomic>
#include <functional>

namespace MeshFlow::Package {
// Thin RAII wrapper over minizip-ng's writer. Entries are UTF-8 named, ZIP64 is
// switched on automatically for large entries and archives, sources are opened
// read-only and streamed in 1 MB chunks so a cancel takes effect mid-file.
class ZipArchiveWriter {
public:
    ZipArchiveWriter();
    ~ZipArchiveWriter();
    ZipArchiveWriter(const ZipArchiveWriter&)=delete;
    ZipArchiveWriter& operator=(const ZipArchiveWriter&)=delete;
    // Creates (or truncates) the archive file. compressionLevel 0 stores, 1..9 deflates.
    bool open(const QString& archivePath,int compressionLevel);
    bool addFile(const QString& sourcePath,const QString& entryName,const std::atomic_bool* cancel=nullptr,
                 const std::function<void(qint64)>& onBytes={});
    bool addDirectory(const QString& entryName);
    bool close();
    bool isOpen() const {return m_open;}
    bool wasCancelled() const {return m_cancelled;}
    QString errorString() const {return m_error;}
private:
    void* m_handle=nullptr;
    bool m_open=false;
    bool m_cancelled=false;
    int m_level=6;
    QString m_error;
};
}
