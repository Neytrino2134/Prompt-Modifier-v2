#include "FolderImageList.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QSet>
#include <algorithm>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <shlwapi.h>
#endif

namespace ImageViewerApp {
namespace {
const QSet<QString>& readableSuffixes() {
    static const QSet<QString> suffixes=[] {
        QSet<QString> formats;
        for(const auto& format:QImageReader::supportedImageFormats())formats.insert(QString::fromLatin1(format).toLower());
        QSet<QString> result;
        for(const auto& extension:associatedExtensions()) {
            // A few Explorer extensions are aliases of the plugin's format name.
            const auto format=extension=="jpe"||extension=="jfif"?QString("jpeg"):extension=="dib"?QString("bmp"):extension;
            if(formats.contains(format)||formats.contains(extension))result.insert(extension);
        }
        return result;
    }();
    return suffixes;
}
}

QStringList associatedExtensions() {
    return {"png","jpg","jpeg","jpe","jfif","bmp","dib","gif","webp","tif","tiff","tga","ico"};
}

bool isModelFile(const QString& path) {
    return QFileInfo(path).suffix().compare("glb", Qt::CaseInsensitive) == 0;
}

bool isSupportedImage(const QString& path) {
    return readableSuffixes().contains(QFileInfo(path).suffix().toLower());
}

int compareNatural(const QString& left,const QString& right) {
#ifdef _WIN32
    return StrCmpLogicalW(reinterpret_cast<LPCWSTR>(left.utf16()),reinterpret_cast<LPCWSTR>(right.utf16()));
#else
    return QString::compare(left,right,Qt::CaseInsensitive);
#endif
}

namespace {
struct SortKey {
    QString path,name,suffix;
    qint64 modified=0;
    explicit SortKey(const QString& file):path(file) {
        const QFileInfo info(file);
        name=info.fileName();suffix=info.suffix().toLower();
        if(info.exists())modified=info.lastModified().toMSecsSinceEpoch();
    }
};
// Ascending comparison; descending simply swaps the operands, like Explorer reversing the whole list.
int compareKeys(const SortKey& a,const SortKey& b,SortField field) {
    if(field==SortField::Date&&a.modified!=b.modified)return a.modified<b.modified?-1:1;
    if(field==SortField::Type)
        if(const int type=QString::compare(a.suffix,b.suffix,Qt::CaseInsensitive))return type;
    return compareNatural(a.name,b.name);
}
}

bool sortsBefore(const QString& left,const QString& right,SortOrder order) {
    const SortKey a(left),b(right);
    return order.descending?compareKeys(b,a,order.field)<0:compareKeys(a,b,order.field)<0;
}

void sortImages(QStringList& files,SortOrder order) {
    std::vector<SortKey> keys;keys.reserve(files.size());
    for(const auto& file:files)keys.emplace_back(file);
    std::sort(keys.begin(),keys.end(),[order](const SortKey& a,const SortKey& b) {
        return order.descending?compareKeys(b,a,order.field)<0:compareKeys(a,b,order.field)<0;
    });
    for(qsizetype i=0;i<files.size();++i)files[i]=keys[size_t(i)].path;
}

QStringList listFolderImages(const QString& folder,SortOrder order) {
    QStringList files;
    const QDir dir(folder);
    for(const auto& info:dir.entryInfoList(QDir::Files|QDir::Readable,QDir::NoSort))
        if(isSupportedImage(info.fileName()) || isModelFile(info.fileName())) files << info.absoluteFilePath();
    sortImages(files,order);
    return files;
}
}
