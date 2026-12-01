#pragma once
#include <QString>
#include <QStringList>

namespace ImageViewerApp {
// Browsing order of the folder list, mirroring Explorer's Name / Date modified / Type columns.
enum class SortField {Name,Date,Type};
struct SortOrder {
    SortField field=SortField::Name;
    bool descending=false;
    bool operator==(const SortOrder&) const=default;
};

// Extensions offered to Explorer and accepted when browsing a folder.
QStringList associatedExtensions();
bool isModelFile(const QString& path);
bool isSupportedImage(const QString& path);
// Explorer order: case-insensitive, digits compared by value ("img2" < "img10").
int compareNatural(const QString& left,const QString& right);
// True when `left` goes before `right` in `order`; ties fall back to the natural name order.
bool sortsBefore(const QString& left,const QString& right,SortOrder order);
void sortImages(QStringList& files,SortOrder order);
QStringList listFolderImages(const QString& folder,SortOrder order={});
}
