#pragma once
#include "core/ToolTypes.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace MeshFlow {class ToolRegistry;}

// A new asset pack of the library: <number>_<Name> with the contents of a source ZIP and its
// category. The result is the fresh layout Blender's preparation expects (asset folders and the
// ZIP in the pack root); blender.prepare_pack then makes !SourceFiles and the working blend.
namespace MeshFlow::Projects {

// The series a pack belongs to; the user may type another one.
QStringList categoryPresets();
// The lowest number no pack folder of the library starts with (01..05, 07, 11 gives 6).
int freePackNumber(const QString& library);
// "08_Meteorite_Rocks": the number with two digits and the name with words joined by '_'.
QString packFolderName(int number,const QString& name);
// The name a source ZIP suggests: "Fantasy_meteorite_rocks_110_2x2_<date>.zip" -> "Fantasy meteorite rocks".
QString nameFromArchive(const QString& zipPath);
// Unpacks a ZIP into an empty folder. Refuses paths that leave it; a single folder wrapping
// every asset folder is removed. {files, folders, images}; empty with an error.
QJsonObject extractSourceZip(const QString& zipPath,const QString& target,QString* error,ToolContext* context=nullptr);

struct NewPack {
    QString library;
    int number=0;           // 0: the first free one
    QString name;
    QString folderName;     // empty: packFolderName()
    QString category;
    QString zip;            // empty: an empty pack
};
// Creates the folder as a whole (nothing is left behind on failure).
// {root, folder, number, category, files, folders, images}; empty with an error.
QJsonObject createPack(const NewPack& pack,QString* error,ToolContext* context=nullptr);

// projects.new_pack_defaults, projects.create_pack
void registerPackTools(ToolRegistry& registry,const QString& storeFile={});
}
