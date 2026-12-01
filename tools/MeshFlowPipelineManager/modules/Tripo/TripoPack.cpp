#include "TripoPack.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

namespace MeshFlow::Tripo {
namespace {
constexpr qint64 MaxImage=20'000'000;
const QStringList& imageFilters() {static const QStringList value{"*.png","*.jpg","*.jpeg","*.webp"};return value;}
const QStringList& modelTypes() {static const QStringList value{"glb","gltf","fbx","obj","stl","usdz","3mf","dae","ply","zip"};return value;}

QString clean(const QString& path) {return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
QString native(const QString& path) {return QDir::toNativeSeparators(path);}
bool fail(QString* error,const QString& message) {if(error)*error=message;return false;}

// The view images of one asset folder (the _000 sheet preview is not one).
QStringList viewImages(const QString& folder) {
    QStringList result;
    for(const auto& name:QDir(folder).entryList(imageFilters(),QDir::Files,QDir::Name)) {
        if(name.endsWith(QLatin1String("_000.png"),Qt::CaseInsensitive))continue;
        const qint64 size=QFileInfo(folder+'/'+name).size();
        if(size>0 && size<=MaxImage)result<<name;
    }
    return result;
}
QString sheetImage(const QString& folder) {
    const auto found=QDir(folder).entryList({"*_000.png"},QDir::Files,QDir::Name);
    return found.isEmpty()?QString():folder+'/'+found.first();
}

QJsonObject matchViews(const QStringList& images) {
    static const QRegularExpression numbered(QStringLiteral(R"(^(.+)_00([1-4])\.png$)"),QRegularExpression::CaseInsensitiveOption);
    QMap<QString,QMap<int,QString>> groups;
    for(const auto& name:images)
        if(const auto m=numbered.match(name);m.hasMatch())groups[m.captured(1).toLower()].insert(m.captured(2).toInt(),name);
    QStringList ordered;   // front, back, left, right
    int complete=0;
    for(const auto& group:std::as_const(groups))
        if(group.size()==4) {++complete;ordered=group.values();}
    if(!groups.isEmpty() && complete!=1)ordered=groups.size()==1?groups.first().values():QStringList();
    QJsonObject files;
    for(const auto& view:views())files.insert(view,QJsonValue::Null);
    if(!groups.isEmpty()) {
        const auto source=groups.size()==1?groups.first():QMap<int,QString>();
        if(complete==1)for(int i=0;i<ordered.size();++i)files.insert(views().at(i),ordered.at(i));
        else for(auto it=source.begin();it!=source.end();++it)files.insert(views().at(it.key()-1),it.value());
        return files;
    }
    // Named views ("rock_front.png"), otherwise the first four in name order.
    static const QRegularExpression words(QStringLiteral("[^a-z]+"));
    QStringList unnamed;
    for(const auto& name:images) {
        const auto parts=QFileInfo(name).completeBaseName().toLower().split(words,Qt::SkipEmptyParts);
        QString matched;
        int matches=0;
        for(const auto& view:views())if(parts.contains(view)) {matched=view;++matches;}
        if(matches==1 && files.value(matched).isNull())files.insert(matched,name);
        else unnamed<<name;
    }
    if(unnamed.size()==images.size())
        for(int i=0;i<qMin(4,int(unnamed.size()));++i)files.insert(views().at(i),unnamed.at(i));
    return files;
}

QByteArray digest(const QString& path) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&file);
    return hash.result();
}
bool sameContent(const QString& a,const QString& b) {
    return QFileInfo(a).size()==QFileInfo(b).size() && !digest(a).isEmpty() && digest(a)==digest(b);
}
// <folder>/<stem>.<suffix>, then <stem>_2, ...; a file with the same content is reused.
QString freeName(const QString& folder,const QString& stem,const QString& suffix,const QString& source,bool* present) {
    for(int i=1;i<1000;++i) {
        const QString target=QStringLiteral("%1/%2%3.%4").arg(folder,stem,i>1?QStringLiteral("_%1").arg(i):QString(),suffix);
        if(!QFileInfo::exists(target))return target;
        if(sameContent(source,target)) {*present=true;return target;}
    }
    return {};
}
int rank(const QString& status) {
    return status=="exported"?4:status=="generated"?3:status=="submitted"?2:status=="submitting"?1:0;
}
QString leaf(const QString& folder) {return folder.section('/',-1);}
}

const QStringList& views() {static const QStringList value{"front","back","left","right"};return value;}
const QStringList& models() {static const QStringList value{"H3.5","H3.1","H3.0","H2.5"};return value;}

QString presetPath(const QString& packRoot) {
    const QString root=clean(packRoot);
    return root.isEmpty()?QString():root+'/'+QFileInfo(root).fileName()+QStringLiteral("-tripo-preset.json");
}

QString modelStem(const QString& assetName) {
    static const QRegularExpression grid(QStringLiteral(R"(_\d+[xX]\d+$)"));
    QString stem=assetName;
    stem.remove(grid);
    return stem.isEmpty()?assetName:stem;
}

QString assetModel(const QString& assetFolder,const QString& assetName) {
    for(const auto& stem:{modelStem(assetName),assetName})
        for(const auto& suffix:modelTypes()) {
            const QString file=assetFolder+'/'+stem+'.'+suffix;
            if(QFileInfo(file).isFile())return file;
        }
    return {};
}

QJsonArray scanAssets(const QString& packRoot) {
    const QString root=clean(packRoot);
    if(root.isEmpty())return {};
    const QString sources=root+QStringLiteral("/!SourceFiles");
    const QString base=QFileInfo(sources).isDir()?sources:root;
    QStringList folders;
    QDirIterator it(base,QDir::Dirs|QDir::NoDotAndDotDot,QDirIterator::Subdirectories);
    while(it.hasNext()) {
        const QString folder=it.next();
        // Without !SourceFiles the pack root is searched: the pipeline's own folders hold no sources.
        const QString top=QDir(root).relativeFilePath(folder).section('/',0,0);
        if(base==root && (top.startsWith('!') || top=="Output" || top=="MediaGallery" || top=="Marketplace" || top=="Textures"))continue;
        folders<<folder;
    }
    std::sort(folders.begin(),folders.end(),[](const QString& a,const QString& b){return a.compare(b,Qt::CaseInsensitive)<0;});
    QJsonArray result;
    for(const auto& folder:folders) {
        const auto images=viewImages(folder);
        if(images.isEmpty())continue;
        result.append(QJsonObject{{"folder",QDir(root).relativeFilePath(folder)},{"selected",true},
                                  {"disabled",QJsonArray()},{"files",matchViews(images)}});
    }
    return result;
}

QJsonObject newPreset(const QString& packRoot) {
    return {{"version",1},{"folderKey",QUuid::createUuid().toString(QUuid::WithoutBraces)},
            {"folder",QFileInfo(clean(packRoot)).fileName()},{"pathHint",""},{"autoExport",false},
            {"assets",scanAssets(packRoot)}};
}

QJsonObject loadPreset(const QString& packRoot,QString* error,bool* exists) {
    if(exists)*exists=false;
    const QString root=clean(packRoot);
    if(root.isEmpty() || !QFileInfo(root).isDir()) {fail(error,QStringLiteral("Pack folder not found: %1").arg(native(packRoot)));return {};}
    QFile file(presetPath(root));
    if(!file.exists()) {
        const auto preset=newPreset(root);
        if(preset.value("assets").toArray().isEmpty()) {fail(error,QStringLiteral("No asset folders with view images in %1").arg(native(root)));return {};}
        return preset;
    }
    if(!file.open(QIODevice::ReadOnly)) {fail(error,QStringLiteral("Cannot read %1").arg(native(file.fileName())));return {};}
    QByteArray bytes=file.readAll();
    if(bytes.startsWith("\xEF\xBB\xBF"))bytes.remove(0,3);
    const auto preset=QJsonDocument::fromJson(bytes).object();
    bool valid=preset.value("version").toInt()==1 && preset.value("assets").isArray()
        && !QUuid::fromString(preset.value("folderKey").toString()).isNull();
    for(const auto& value:preset.value("assets").toArray()) {
        const auto row=value.toObject();
        const QString folder=row.value("folder").toString();
        valid=valid && row.value("files").isObject() && row.value("disabled").isArray() && !folder.startsWith('/')
              && !folder.contains(':') && !folder.split('/').contains(QStringLiteral(".."));
    }
    if(!valid) {fail(error,QStringLiteral("Not a Tripo pack preset: %1").arg(native(file.fileName())));return {};}
    if(exists)*exists=true;
    return preset;
}

bool savePreset(const QString& packRoot,const QJsonObject& preset,QString* error) {
    QSaveFile file(presetPath(packRoot));
    if(!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(preset).toJson(QJsonDocument::Indented))<0 || !file.commit())
        return fail(error,QStringLiteral("Cannot write %1: %2").arg(native(file.fileName()),file.errorString()));
    return true;
}

QJsonObject describePreset(const QString& packRoot,const QJsonObject& preset,bool exists) {
    const QString root=clean(packRoot);
    QJsonArray assets;
    QMap<QString,int> counts;
    int selected=0,models=0;
    for(const auto& value:preset.value("assets").toArray()) {
        const auto row=value.toObject();
        const QString folder=row.value("folder").toString();
        const QString path=folder.isEmpty()?root:root+'/'+folder;
        const QString name=folder.isEmpty()?QFileInfo(root).fileName():leaf(folder);
        const auto files=row.value("files").toObject();
        const auto disabled=row.value("disabled").toArray();
        QJsonObject viewData;
        QStringList missing;
        int enabled=0;
        for(const auto& view:views()) {
            const QString file=files.value(view).toString();
            const bool on=!disabled.contains(view);
            const bool there=!file.isEmpty() && QFileInfo(path+'/'+file).isFile();
            if(!file.isEmpty() && !there)missing<<file;
            if(on && there)++enabled;
            viewData.insert(view,QJsonObject{{"file",file},{"path",there?path+'/'+file:QString()},{"enabled",on}});
        }
        const auto job=row.value("job").toObject();
        QString status=job.value("status").toString();
        QString problem;
        if(!QFileInfo(path).isDir())problem=QStringLiteral("The asset folder is missing.");
        else if(!missing.isEmpty())problem=QStringLiteral("Missing images: %1").arg(missing.join(", "));
        else if(!enabled)problem=QStringLiteral("No view is switched on.");
        if(status.isEmpty())status=problem.isEmpty()?QStringLiteral("ready"):QStringLiteral("missing_files");
        const QString model=assetModel(path,name);
        ++counts[status];
        if(row.value("selected").toBool())++selected;
        if(!model.isEmpty())++models;
        assets.append(QJsonObject{{"folder",folder},{"name",name},{"path",path},{"sheet",sheetImage(path)},
            {"selected",row.value("selected").toBool()},{"status",status},{"problem",problem},{"job",job},{"model",model},
            {"images",QJsonArray::fromStringList(viewImages(path))},{"views",viewData}});
    }
    QJsonObject totals{{"assets",assets.size()},{"selected",selected},{"models",models}};
    for(auto it=counts.begin();it!=counts.end();++it)totals.insert(it.key(),it.value());
    return {{"pack_root",root},{"path",presetPath(root)},{"exists",exists},{"folder",preset.value("folder")},
            {"auto_export",preset.value("autoExport").toBool()},{"counts",totals},{"assets",assets}};
}

int assetIndex(const QJsonObject& preset,const QString& name) {
    const auto assets=preset.value("assets").toArray();
    int found=-1;
    for(int i=0;i<assets.size();++i) {
        const QString folder=assets.at(i).toObject().value("folder").toString();
        if(folder==name)return i;
        if(leaf(folder).compare(name,Qt::CaseInsensitive)==0 || modelStem(leaf(folder)).compare(name,Qt::CaseInsensitive)==0)
            found=found==-1?i:-2;
    }
    return found<0?-1:found;
}

bool editPreset(const QString& packRoot,QJsonObject& preset,const QJsonObject& changes,QString* error) {
    const QString root=clean(packRoot);
    if(changes.value("rescan").toBool()) {
        const auto found=scanAssets(root);
        QJsonArray merged;
        QStringList known;
        for(const auto& value:preset.value("assets").toArray()) {
            const auto row=value.toObject();
            const QString folder=row.value("folder").toString();
            known<<folder;
            if(row.contains("job") || QFileInfo(root+'/'+folder).isDir())merged.append(row);
        }
        for(const auto& value:found)if(!known.contains(value.toObject().value("folder").toString()))merged.append(value);
        preset.insert("assets",merged);
    }
    if(changes.contains("auto_export"))preset.insert("autoExport",changes.value("auto_export").toBool());
    if(changes.contains("path_hint"))preset.insert("pathHint",changes.value("path_hint").toString());

    const bool slotChange=changes.contains("view") || changes.contains("swap") || changes.contains("model_id");
    if(!slotChange && !changes.contains("selected"))return true;
    auto assets=preset.value("assets").toArray();
    QList<int> rows;
    for(const auto& value:changes.value("assets").toArray()) {
        const int index=assetIndex(preset,value.toString());
        if(index<0)return fail(error,QStringLiteral("No single asset called \"%1\" in the preset.").arg(value.toString()));
        rows<<index;
    }
    if(rows.isEmpty()) {
        if(slotChange)return fail(error,"Name the assets (assets[]) whose views or job change.");
        for(int i=0;i<assets.size();++i)rows<<i;
    }
    if((changes.contains("file") || changes.contains("import_file") || changes.contains("model_id")) && rows.size()!=1)
        return fail(error,"A file or a model ID is set for one asset at a time.");
    const QString view=changes.value("view").toString();
    if(changes.contains("view") && !views().contains(view))return fail(error,QStringLiteral("Unknown view: %1").arg(view));
    const auto swap=changes.value("swap").toArray();
    if(changes.contains("swap") && (swap.size()!=2 || !views().contains(swap.at(0).toString()) || !views().contains(swap.at(1).toString())))
        return fail(error,"swap needs two views.");

    for(const int index:rows) {
        auto row=assets.at(index).toObject();
        const QString folder=root+'/'+row.value("folder").toString();
        auto files=row.value("files").toObject();
        if(changes.contains("selected"))row.insert("selected",changes.value("selected").toBool());
        if(!view.isEmpty()) {
            QString file;
            bool assign=false;
            if(changes.contains("import_file")) {
                const QString source=clean(changes.value("import_file").toString());
                const QFileInfo info(source);
                if(!info.isFile() || !QStringList{"png","jpg","jpeg","webp"}.contains(info.suffix().toLower()) || info.size()<1 || info.size()>MaxImage)
                    return fail(error,"Use an existing JPG, PNG or WEBP image under 20 MB.");
                if(info.absolutePath().compare(QFileInfo(folder).absoluteFilePath(),Qt::CaseInsensitive)==0)file=info.fileName();
                else {
                    bool present=false;
                    const QString target=freeName(folder,info.completeBaseName(),info.suffix(),source,&present);
                    if(target.isEmpty() || (!present && !QFile::copy(source,target)))
                        return fail(error,QStringLiteral("Cannot copy the image into %1").arg(native(folder)));
                    file=QFileInfo(target).fileName();
                }
                assign=true;
            } else if(changes.contains("file")) {
                file=changes.value("file").toString();
                if(!file.isEmpty() && (file.contains('/') || file.contains('\\') || !QFileInfo(folder+'/'+file).isFile()))
                    return fail(error,QStringLiteral("No image \"%1\" in the asset folder.").arg(file));
                assign=true;
            }
            if(assign) {
                // An image stays in one slot: it trades places with the one it replaces.
                for(const auto& other:views())
                    if(other!=view && !file.isEmpty() && files.value(other).toString()==file)files.insert(other,files.value(view));
                files.insert(view,file.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(file));
            }
            if(changes.contains("enabled")) {
                QJsonArray disabled;
                for(const auto& value:row.value("disabled").toArray())if(value.toString()!=view)disabled.append(value);
                if(!changes.value("enabled").toBool())disabled.append(view);
                row.insert("disabled",disabled);
            }
        }
        if(swap.size()==2) {
            const QString a=swap.at(0).toString(),b=swap.at(1).toString();
            const QJsonValue first=files.value(a);
            files.insert(a,files.value(b));
            files.insert(b,first);
        }
        if(changes.contains("model_id")) {
            static const QRegularExpression id(QStringLiteral("^[a-f0-9]{8}(-[a-f0-9]{4}){3}-[a-f0-9]{12}$"));
            const QString model=changes.value("model_id").toString().trimmed().toLower();
            if(!id.match(model).hasMatch())return fail(error,"Invalid Tripo model ID.");
            if(row.value("job").toObject().value("status").toString()=="exported")return fail(error,"This asset's model is already exported.");
            row.insert("job",QJsonObject{{"status","submitted"},{"modelId",model}});
        }
        row.insert("files",files);
        assets.replace(index,row);
    }
    preset.insert("assets",assets);
    return true;
}

int mergeJobs(QJsonObject& preset,const QJsonArray& queueAssets) {
    auto assets=preset.value("assets").toArray();
    int changed=0;
    for(const auto& value:queueAssets) {
        const auto source=value.toObject();
        const auto job=source.value("job").toObject();
        if(job.isEmpty())continue;
        const int index=assetIndex(preset,source.value("folder").toString());
        if(index<0)continue;
        auto row=assets.at(index).toObject();
        const auto own=row.value("job").toObject();
        const bool same=own.value("modelId")==job.value("modelId");
        const int theirs=rank(job.value("status").toString()),mine=rank(own.value("status").toString());
        // Another model ID replaces the stored one only when it is a real job (a reset and a new run).
        if(!(theirs>mine || (same && theirs==mine) || (!same && theirs>1)))continue;
        auto next=job;
        // The moved file's new place is kept.
        if(same && own.contains("file") && theirs==mine)next.insert("file",own.value("file"));
        if(next==own)continue;
        row.insert("job",next);
        assets.replace(index,row);
        ++changed;
    }
    if(changed)preset.insert("assets",assets);
    return changed;
}

QString moveModel(const QString& source,const QString& folder,const QString& name,QString* error) {
    const QFileInfo info(source);
    const QString suffix=info.suffix().toLower();
    if(!info.isFile() || !modelTypes().contains(suffix)) {fail(error,QStringLiteral("Downloaded model not found: %1").arg(native(source)));return {};}
    if(!QDir().mkpath(folder)) {fail(error,QStringLiteral("Cannot create %1").arg(native(folder)));return {};}
    bool present=false;
    const QString target=freeName(folder,name,suffix,source,&present);
    if(target.isEmpty()) {fail(error,QStringLiteral("No free file name for %1 in %2").arg(name,native(folder)));return {};}
    if(present) {
        if(QFileInfo(target).canonicalFilePath()!=info.canonicalFilePath())QFile::remove(source);
        return target;
    }
    if(QFile::rename(source,target))return target;
    // Another drive: copy, compare, then remove the download.
    if(QFile::copy(source,target) && sameContent(source,target)) {QFile::remove(source);return target;}
    QFile::remove(target);
    fail(error,QStringLiteral("Cannot move %1 to %2").arg(native(source),native(target)));
    return {};
}

QString findDownload(const QString& saved) {
    const QFileInfo info(clean(saved));
    if(saved.trimmed().isEmpty())return {};
    if(info.isFile())return info.absoluteFilePath();
    const QString root=info.absolutePath();
    QStringList folders;
    for(const auto& name:QDir(root).entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks))folders<<root+'/'+name;
    // Prompt Modifier 2's sorter may move a type to any folder.
    QFile state(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)+QStringLiteral("/PromptModifier2/ClipboardHub/download-sorter.json"));
    if(state.open(QIODevice::ReadOnly)) {
        const QString target=QJsonDocument::fromJson(state.readAll()).object().value("rules").toObject()
                                 .value(info.suffix().toLower()).toObject().value("folder").toString();
        if(QDir::isAbsolutePath(target))folders<<QDir::cleanPath(target);
    }
    // The sorter numbers a taken name "name (2).ext": the newest one is this download.
    const QRegularExpression variant(QStringLiteral(R"(^%1( \(\d+\))?\.%2$)").arg(QRegularExpression::escape(info.completeBaseName()),
        QRegularExpression::escape(info.suffix())),QRegularExpression::CaseInsensitiveOption);
    QFileInfo newest;
    for(const auto& folder:std::as_const(folders))
        for(const auto& file:QDir(folder).entryInfoList(QDir::Files|QDir::NoSymLinks))
            if(variant.match(file.fileName()).hasMatch() && (newest.filePath().isEmpty() || file.lastModified()>newest.lastModified()))newest=file;
    return newest.filePath().isEmpty()?QString():newest.absoluteFilePath();
}

QStringList importDownloads(const QString& packRoot,QJsonObject& preset,QStringList* problems) {
    const QString root=clean(packRoot);
    auto assets=preset.value("assets").toArray();
    QStringList imported;
    for(int i=0;i<assets.size();++i) {
        auto row=assets.at(i).toObject();
        auto job=row.value("job").toObject();
        const QString file=clean(job.value("file").toString());
        if(job.value("status").toString()!="exported" || file.isEmpty())continue;
        const QString folder=root+'/'+row.value("folder").toString();
        if(file.startsWith(root+'/',Qt::CaseInsensitive) && QFileInfo(file).isFile())continue;
        QString why;
        const QString found=findDownload(file);
        const QString target=moveModel(found.isEmpty()?file:found,folder,modelStem(leaf(folder)),&why);
        if(target.isEmpty()) {
            // Already moved by an earlier pass: the panel still reports the download path.
            const QString present=assetModel(folder,leaf(folder));
            if(present.isEmpty()) {if(problems)problems->append(why);continue;}
            job.insert("file",present);
        } else {
            job.insert("file",target);
            imported<<target;
        }
        row.insert("job",job);
        assets.replace(i,row);
    }
    preset.insert("assets",assets);
    return imported;
}
}
