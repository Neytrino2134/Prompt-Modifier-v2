#include "PackCreator.h"
#include "PackInspector.h"
#include "ProjectStore.h"
#include "core/ToolRegistry.h"
#include "mz.h"
#include "mz_strm.h"
#include "mz_zip.h"
#include "mz_zip_rw.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QStorageInfo>
#include <QUuid>
#include <vector>

namespace MeshFlow::Projects {
namespace {
constexpr qint64 MaxUnpacked=40LL*1024*1024*1024;
const QRegularExpression& assetFolder() {
    static const QRegularExpression pattern(QStringLiteral(R"(_\d+_\d+[xX]\d+$)"));
    return pattern;
}
struct Entry {QString path;bool directory=false;qint64 size=0;};

QString entryName(const mz_zip_file* info) {
    const QString name=(info->flag & MZ_ZIP_FLAG_UTF8)?QString::fromUtf8(info->filename):QString::fromLocal8Bit(info->filename);
    return QDir::fromNativeSeparators(name);
}
// A relative path that stays inside the target folder and can be written on Windows.
bool safeEntry(const QString& path) {
    if(path.isEmpty() || path.startsWith('/') || path.contains(':'))return false;
    static const QRegularExpression forbidden(QStringLiteral(R"([<>"|?*\x00-\x1f])"));
    static const QRegularExpression device(QStringLiteral(R"(^(con|prn|aux|nul|com\d|lpt\d)(\..*)?$)"),QRegularExpression::CaseInsensitiveOption);
    for(const auto& part:path.split('/',Qt::SkipEmptyParts))
        if(part==QLatin1String(".") || part==QLatin1String("..") || part.endsWith('.') || part.endsWith(' ')
           || forbidden.match(part).hasMatch() || device.match(part).hasMatch())return false;
    return true;
}
bool ignored(const QString& path) {
    const QString name=path.section('/',-1);
    return path.startsWith(QLatin1String("__MACOSX/")) || name==QLatin1String(".DS_Store") || name.compare(QLatin1String("Thumbs.db"),Qt::CaseInsensitive)==0;
}
bool isImage(const QString& path) {
    static const QStringList types{"png","jpg","jpeg","webp","tif","tiff","bmp","exr"};
    return types.contains(QFileInfo(path).suffix().toLower());
}
// "Pack/Rocks_001_2x2/a.png" in an archive that only wraps its folders: drop "Pack/".
QString wrapper(const QList<Entry>& entries) {
    QString first;
    bool nested=false;
    for(const auto& entry:entries) {
        if(entry.directory)continue;
        const QString head=entry.path.section('/',0,0);
        if(!entry.path.contains('/') || (!first.isEmpty() && head!=first))return {};
        first=head;
        nested=nested || entry.path.count('/')>1;
    }
    return nested && !assetFolder().match(first).hasMatch()?first+'/':QString();
}
}

QStringList categoryPresets() {
    return {"Desert Environment","Volcanic Environment","Rocky Mountain Environment","Forest Environment","Fantasy Environment",
            "Space Environment","Dungeon Environment","Ice Environment","Swamp Environment","Coastal Environment"};
}

int freePackNumber(const QString& library) {
    static const QRegularExpression numbered(QStringLiteral(R"(^!?(\d+)[a-zA-Z]?[\s_\-])"));
    QSet<int> used;
    for(const auto& folder:QDir(library).entryList(QDir::Dirs|QDir::NoDotAndDotDot)) {
        const auto match=numbered.match(folder);
        if(match.hasMatch())used.insert(match.captured(1).toInt());
    }
    int number=1;
    while(used.contains(number))++number;
    return number;
}

QString packFolderName(int number,const QString& name) {
    static const QRegularExpression separators(QStringLiteral(R"([^A-Za-z0-9]+)"));
    QStringList words=name.split(separators,Qt::SkipEmptyParts);
    for(auto& word:words)word[0]=word.at(0).toUpper();
    if(words.isEmpty() || number<1)return {};
    return QStringLiteral("%1_%2").arg(number,2,10,QChar('0')).arg(words.join('_'));
}

QString nameFromArchive(const QString& zipPath) {
    QString name=QFileInfo(zipPath).completeBaseName();
    static const QRegularExpression stamp(QStringLiteral(R"(([_ ]\d+)?([_ ]\d+[xX]\d+)?([_ ]images)?[_ ]\d{4}-\d{2}-\d{2}[_ ]\d{2}-\d{2}-\d{2}$)"));
    name.remove(stamp);
    return name.replace('_',' ').simplified();
}

QJsonObject extractSourceZip(const QString& zipPath,const QString& target,QString* error,ToolContext* context) {
    const auto fail=[error](const QString& message){if(error)*error=message;return QJsonObject();};
    if(!QFileInfo(zipPath).isFile())return fail(QStringLiteral("ZIP not found: %1").arg(QDir::toNativeSeparators(zipPath)));
    void* reader=mz_zip_reader_create();
    if(!reader)return fail(QStringLiteral("The ZIP reader could not be created."));
    const auto close=[&reader]{mz_zip_reader_close(reader);mz_zip_reader_delete(&reader);};
    const QByteArray path=QDir::toNativeSeparators(zipPath).toUtf8();
    if(mz_zip_reader_open_file(reader,path.constData())!=MZ_OK) {
        mz_zip_reader_delete(&reader);
        return fail(QStringLiteral("Not a readable ZIP archive: %1").arg(QFileInfo(zipPath).fileName()));
    }
    // Everything is checked before the first byte is written.
    QList<Entry> entries;
    qint64 total=0;
    QSet<QString> names;
    int32_t status=mz_zip_reader_goto_first_entry(reader);
    while(status==MZ_OK) {
        mz_zip_file* info=nullptr;
        if(mz_zip_reader_entry_get_info(reader,&info)!=MZ_OK || !info) {close();return fail(QStringLiteral("Unreadable entry in the ZIP."));}
        const QString name=entryName(info);
        const bool directory=mz_zip_reader_entry_is_dir(reader)==MZ_OK;
        if(!safeEntry(name)) {close();return fail(QStringLiteral("Unsafe path in the ZIP: %1").arg(name));}
        if(!ignored(name)) {
            if(!directory) {
                if(names.contains(name.toCaseFolded())) {close();return fail(QStringLiteral("The ZIP holds %1 twice.").arg(name));}
                names.insert(name.toCaseFolded());
                total+=info->uncompressed_size;
            }
            entries<<Entry{name,directory,info->uncompressed_size};
        }
        status=mz_zip_reader_goto_next_entry(reader);
    }
    if(status!=MZ_END_OF_LIST) {close();return fail(QStringLiteral("The ZIP is damaged."));}
    if(names.isEmpty()) {close();return fail(QStringLiteral("The ZIP holds no files."));}
    if(total>MaxUnpacked) {close();return fail(QStringLiteral("The ZIP unpacks to more than 40 GB."));}
    if(!QDir().mkpath(target)) {close();return fail(QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(target)));}
    const QStorageInfo volume(target);
    if(volume.isValid() && volume.bytesAvailable()<total+256LL*1024*1024) {close();return fail(QStringLiteral("Not enough free space for the unpacked files."));}

    const QString strip=wrapper(entries);
    std::vector<char> buffer(1<<20);
    int files=0,images=0;
    QSet<QString> folders;
    qint64 written=0;
    status=mz_zip_reader_goto_first_entry(reader);
    while(status==MZ_OK) {
        if(context && context->isCancelled()) {close();return fail(QStringLiteral("Cancelled."));}
        mz_zip_file* info=nullptr;
        mz_zip_reader_entry_get_info(reader,&info);
        QString name=entryName(info);
        const bool directory=mz_zip_reader_entry_is_dir(reader)==MZ_OK;
        if(!ignored(name) && !directory) {
            if(!strip.isEmpty() && name.startsWith(strip))name=name.mid(strip.size());
            const QString file=target+'/'+name;
            if(name.contains('/'))folders.insert(name.section('/',0,0));
            QDir().mkpath(QFileInfo(file).absolutePath());
            QFile out(file);
            if(!out.open(QIODevice::WriteOnly) || mz_zip_reader_entry_open(reader)!=MZ_OK) {close();return fail(QStringLiteral("Cannot write %1").arg(name));}
            qint64 size=0;
            int32_t read=0;
            while((read=mz_zip_reader_entry_read(reader,buffer.data(),int32_t(buffer.size())))>0) {
                size+=read;
                // An entry larger than it declares would pass the size limit.
                if(size>info->uncompressed_size || out.write(buffer.data(),read)!=read)break;
            }
            if(mz_zip_reader_entry_close(reader)!=MZ_OK || read<0 || size!=info->uncompressed_size || !out.flush()) {
                close();
                return fail(QStringLiteral("%1 is damaged in the ZIP or could not be written.").arg(name));
            }
            ++files;
            if(isImage(name))++images;
            written+=size;
            if(context) {
                ToolProgress progress;
                progress.overall=total?double(written)/double(total):0;
                progress.current=name;
                progress.filesDone=files;
                progress.filesTotal=names.size();
                context->progress(progress);
            }
        }
        status=mz_zip_reader_goto_next_entry(reader);
    }
    close();
    return {{"files",files},{"images",images},{"folders",int(folders.size())}};
}

QJsonObject createPack(const NewPack& pack,QString* error,ToolContext* context) {
    const auto fail=[error](const QString& message){if(error)*error=message;return QJsonObject();};
    const QString library=pack.library.trimmed().isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(pack.library.trimmed()));
    if(library.isEmpty() || !QFileInfo(library).isDir())return fail(QStringLiteral("Pack catalog not found: %1").arg(QDir::toNativeSeparators(library)));
    const int number=pack.number>0?pack.number:freePackNumber(library);
    if(number>999)return fail(QStringLiteral("The pack number must be 1..999."));
    const QString folder=pack.folderName.trimmed().isEmpty()?packFolderName(number,pack.name):pack.folderName.trimmed();
    static const QRegularExpression valid(QStringLiteral(R"(^(\d+)[a-z]?_[A-Za-z0-9_]+$)"));
    const auto match=valid.match(folder);
    if(folder.isEmpty())return fail(QStringLiteral("Give the pack a name in Latin letters."));
    // Unreal asset names are made from the folder name.
    if(!match.hasMatch() || folder.size()>80)
        return fail(QStringLiteral("Folder name \"%1\": use the number, '_' and Latin letters, digits or '_' (up to 80 characters).").arg(folder));
    if(match.captured(1).toInt()!=number)return fail(QStringLiteral("The folder name must start with the pack number %1.").arg(number));
    static const QRegularExpression other(QStringLiteral(R"(^!?(\d+)[\s_\-])"));
    for(const auto& existing:QDir(library).entryList(QDir::Dirs|QDir::NoDotAndDotDot)) {
        if(existing.compare(folder,Qt::CaseInsensitive)==0)return fail(QStringLiteral("The folder %1 already exists.").arg(existing));
        const auto taken=other.match(existing);
        if(taken.hasMatch() && taken.captured(1).toInt()==number)
            return fail(QStringLiteral("Number %1 belongs to %2; the first free one is %3.").arg(number).arg(existing).arg(freePackNumber(library)));
    }
    const QString root=library+'/'+folder;
    const QString staging=library+QStringLiteral("/.meshflow-new-")+QUuid::createUuid().toString(QUuid::Id128).left(12);
    if(!QDir().mkpath(staging))return fail(QStringLiteral("Cannot write into %1").arg(QDir::toNativeSeparators(library)));
    const auto abandon=[&](const QString& message){QDir(staging).removeRecursively();return fail(message);};
    QJsonObject contents{{"files",0},{"images",0},{"folders",0}};
    if(!pack.zip.trimmed().isEmpty()) {
        const QString zip=QDir::cleanPath(QDir::fromNativeSeparators(pack.zip.trimmed()));
        QString why;
        contents=extractSourceZip(zip,staging,&why,context);
        if(contents.isEmpty())return abandon(why);
        // The archive itself is kept with the sources, as in every pack.
        if(!QFile::copy(zip,staging+'/'+QFileInfo(zip).fileName()))return abandon(QStringLiteral("Cannot copy the ZIP into the pack."));
    }
    const QString category=pack.category.simplified();
    if(!category.isEmpty()) {
        QString why;
        if(!saveProjectFile(staging,{{"schema",1},{"category",category}},&why))return abandon(why);
    }
    if(!QDir().rename(staging,root))return abandon(QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(root)));
    contents.insert("root",root);
    contents.insert("folder",folder);
    contents.insert("number",number);
    contents.insert("category",category);
    return contents;
}

void registerPackTools(ToolRegistry& registry,const QString& storeFile) {
    const auto text=[](const QString& description){return QJsonObject{{"type","string"},{"description",description}};};
    ToolDescriptor defaults;
    defaults.id="projects.new_pack_defaults";defaults.module="projects";defaults.title="New Pack Defaults";
    defaults.description="The pack catalog, its first free pack number and the known categories. Read-only.";
    defaults.inputSchema={{"type","object"},{"properties",QJsonObject{{"library",text("Pack catalog; default: the saved one")}}}};
    defaults.pathArguments={"library"};
    registry.registerTool(defaults,[storeFile](const QJsonObject& args,ToolContext&){
        const ProjectStore store(storeFile);
        const QString library=args.value("library").toString(store.library());
        QStringList categories=categoryPresets();
        for(const auto& value:store.packs()) {
            const QString used=value.toObject().value("category").toString();
            if(!used.isEmpty() && !categories.contains(used,Qt::CaseInsensitive))categories<<used;
        }
        return ToolResult::success({{"library",library},{"number",freePackNumber(library)},{"categories",QJsonArray::fromStringList(categories)}});
    });

    ToolDescriptor create;
    create.id="projects.create_pack";create.module="projects";create.title="Create Asset Pack";
    create.description="Creates <number>_<Name> in the pack catalog, unpacks the source ZIP into it (and keeps the ZIP) and stores the category. "
                       "Then run blender.prepare_pack on the returned root: it makes !SourceFiles and the working blend.";
    create.inputSchema={{"type","object"},{"properties",QJsonObject{
        {"library",text("The pack catalog folder")},{"name",text("Pack name in Latin letters, e.g. Meteorite Rocks")},
        {"number",QJsonObject{{"type","integer"},{"description","Pack number; default: the first free one"}}},
        {"folder_name",text("Folder name; default <number>_<Name>")},{"category",text("Series, e.g. Desert Environment")},
        {"zip",text("Source ZIP with the asset folders; omit for an empty pack")}}},{"required",QJsonArray{"library","name"}}};
    create.pathArguments={"library","zip"};
    create.writesFiles=true;create.requiresConfirmation=true;
    registry.registerTool(create,[storeFile](const QJsonObject& args,ToolContext& context){
        NewPack pack;
        pack.library=args.value("library").toString();
        pack.name=args.value("name").toString();
        pack.number=args.value("number").toInt();
        pack.folderName=args.value("folder_name").toString();
        pack.category=args.value("category").toString();
        pack.zip=args.value("zip").toString();
        QString error;
        auto result=createPack(pack,&error,&context);
        if(result.isEmpty())return ToolResult::failure(error);
        context.info(QStringLiteral("Created %1: %2 asset folder(s), %3 image(s).").arg(result.value("folder").toString())
                         .arg(result.value("folders").toInt()).arg(result.value("images").toInt()));
        QString note;
        if(!ProjectStore(storeFile).refresh(result.value("root").toString(),&note))context.warning(note);
        return ToolResult::success(result);
    });
}
}
