#include "FolderImageList.h"
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QSet>
#include <algorithm>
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

QStringList listFolderImages(const QString& folder) {
    QStringList files;
    const QDir dir(folder);
    for(const auto& info:dir.entryInfoList(QDir::Files|QDir::Readable,QDir::NoSort))
        if(isSupportedImage(info.fileName()))files<<info.absoluteFilePath();
    std::sort(files.begin(),files.end(),[](const QString& a,const QString& b) {
        return compareNatural(QFileInfo(a).fileName(),QFileInfo(b).fileName())<0;
    });
    return files;
}
}
