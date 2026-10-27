#pragma once
#include <QString>
#include <QStringList>

namespace ImageViewerApp {
// Extensions offered to Explorer and accepted when browsing a folder.
QStringList associatedExtensions();
bool isSupportedImage(const QString& path);
// Explorer order: case-insensitive, digits compared by value ("img2" < "img10").
int compareNatural(const QString& left,const QString& right);
QStringList listFolderImages(const QString& folder);
}
