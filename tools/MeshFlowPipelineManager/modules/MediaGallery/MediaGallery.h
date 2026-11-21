#pragma once
#include "core/ToolTypes.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

namespace MeshFlow {
class ToolRegistry;
}

// Media Gallery: the stage between Package Builder and Marketplace Publishing.
//  1. pack       — the finished asset pack (the folder chosen in Package Builder, or any other);
//  2. copy       — <pack>/!Renders -> TempAssets/!Renders and the newest Unreal export's
//                  <Asset>_Renders folder -> TempAssets/!UnrealRenders, replacing files;
//  3. templates  — Photoshop opens the gallery and all-assets PSD templates;
//  4. manual     — the gallery is prepared in Photoshop and exported to FAB_Media_Gallery-assets;
//  5. collect    — FAB_Media_Gallery-assets -> <pack>/MediaGallery/FAB, replacing files.
namespace MeshFlow::Media {

// Environment: where Photoshop, the templates and their linked folders live. QSettings "media_gallery/".
struct GalleryConfig {
    QString photoshopPath;     // Photoshop.exe
    QString galleryTemplate;   // FAB_Media_Gallery.psd
    QString assetsTemplate;    // TempAssets/TemplateAllAssets.psd
    QString rendersDir;        // TempAssets/!Renders
    QString unrealRendersDir;  // TempAssets/!UnrealRenders
    QString resultsDir;        // FAB_Media_Gallery-assets (Photoshop export)
    static GalleryConfig defaults();
    static GalleryConfig load();
    void save() const;
    QStringList problems() const;  // missing Photoshop / templates
    QJsonObject toJson() const;
};

// What a pack offers to the gallery.
struct PackSources {
    QString packRoot;
    QString renders;          // <pack>/!Renders, empty when missing
    QString unrealExport;     // newest !Unreal/FinalProject/<Asset>_Unreal_<date_time> with a *_Renders folder
    QString unrealRenders;    // its <Asset>_Renders folder
    QString galleryFolder;    // <pack>/MediaGallery/FAB (may not exist yet)
    QStringList notes;
    QJsonObject toJson() const;
};
PackSources findSources(const QString& packRoot);
QString packGalleryFolder(const QString& packRoot);

struct FolderStats {qint64 files=0;qint64 bytes=0;};
FolderStats folderStats(const QString& folder);

// Copies every file of source into target (sub-folders kept), replacing files of the same name.
// Each file goes to a partial file first and is renamed over the old one only when complete.
// removeStale: files in target that source does not have go to the Recycle Bin.
struct CopyResult {
    qint64 copied=0;
    qint64 bytes=0;
    qint64 removed=0;
    QStringList errors;
    bool cancelled=false;
    QJsonObject toJson() const;
};
// Refuses a target that is empty, a drive root, or overlaps the source.
QString checkCopyPair(const QString& source,const QString& target);
CopyResult copyFolder(const QString& source,const QString& target,bool removeStale,const std::atomic_bool* cancel,
                      const std::function<void(qint64 bytes,const QString& file)>& onBytes={});

void registerTools(ToolRegistry& registry);
}
