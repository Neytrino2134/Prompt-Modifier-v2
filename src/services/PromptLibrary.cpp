#include "PromptLibrary.h"
#include <QFile>
#include <QSaveFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QUuid>
#include <QSet>
#include <algorithm>
#include <functional>
#include <QHash>
namespace Services {
PromptLibrary& PromptLibrary::instance(){static PromptLibrary lib(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/prompt-library.json");return lib;}
PromptLibrary::PromptLibrary(QString path,QObject* parent):QObject(parent),m_path(std::move(path)) {
    QFile f(m_path);if(f.exists()) {
        m_damaged=true;
        if(!f.open(QIODevice::ReadOnly)){m_error=f.errorString();return;}
        const auto root=QJsonDocument::fromJson(f.readAll()).object();
        if(root["format"]!="PromptModifier2.Library" || root["version"].toInt()!=1 || !root["items"].isArray()){m_error="Invalid library. Import a valid catalog or repair the file.";return;}
        QVector<PromptLibraryItem> entries;for(const auto& v:root["items"].toArray()){auto o=v.toObject();entries.push_back({o["id"].toString(),o["parent"].toString(),o["name"].toString(),o["content"].toString(),o["folder"].toBool()});}
        if(valid(entries)){m_items=entries;m_damaged=false;}return;
    }
    commit({{"basic","","Basic Promts","",true},{"background","basic","Fill background","Fill the white background with the surroundings",false},{"watermarks","basic","Remove all watermarks","Remove all watermarks, logos, text overlays, and advertisement banners from the image. Restore the original background naturally, blending colors and textures smoothly. Keep all other visual elements unchanged and realistic.",false},{"concept","basic","Character concept","Create a character concept based on the provided image. The character is standing full-length against a gray background.",false}});
}
bool PromptLibrary::valid(const QVector<PromptLibraryItem>& entries) {
    if(entries.size()>10000){m_error="Library exceeds 10000 items.";return false;}
    QHash<QString,PromptLibraryItem> map;for(const auto& i:entries){if(i.id.isEmpty() || i.name.trimmed().isEmpty() || map.contains(i.id)){m_error="Invalid library IDs or names.";return false;}map[i.id]=i;}
    for(const auto& i:entries){QSet<QString> seen;QString parent=i.parent;seen.insert(i.id);int depth=0;
        while(!parent.isEmpty()){if(seen.contains(parent) || !map.contains(parent) || !map[parent].folder || ++depth>64){m_error="Invalid or cyclic library folder hierarchy.";return false;}seen.insert(parent);parent=map[parent].parent;}
    }return true;
}
bool PromptLibrary::commit(QVector<PromptLibraryItem> entries) {
    if(!valid(entries))return false;
    if(m_damaged){const auto backup=m_path+".corrupt-"+QUuid::createUuid().toString(QUuid::WithoutBraces);if(!QFile::copy(m_path,backup)){m_error="Cannot preserve damaged library. Save was blocked.";return false;}m_damaged=false;}
    QJsonArray array;for(const auto& i:entries)array.append(QJsonObject{{"id",i.id},{"parent",i.parent},{"name",i.name},{"content",i.content},{"folder",i.folder}});
    QDir().mkpath(QFileInfo(m_path).absolutePath());QSaveFile file(m_path);const auto bytes=QJsonDocument(QJsonObject{{"format","PromptModifier2.Library"},{"version",1},{"items",array}}).toJson();
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()){m_error=file.errorString();return false;}m_items=std::move(entries);m_error.clear();emit changed();return true;
}
QString PromptLibrary::add(QString name,QString content,QString parent,bool folder) {
    auto items=m_items;QString id=QUuid::createUuid().toString(QUuid::WithoutBraces);items.push_back({id,parent,name.trimmed(),content,folder});return commit(items)?id:QString{};
}
bool PromptLibrary::update(const QString& id,QString name,QString content) {auto entries=m_items;for(auto& i:entries)if(i.id==id){i.name=name.trimmed();if(!i.folder)i.content=content;return commit(entries);}m_error="Library item no longer exists.";return false;}
bool PromptLibrary::remove(const QString& id) {
    QSet<QString> removed{id};bool more=true;while(more){more=false;for(const auto& i:m_items)if(removed.contains(i.parent) && !removed.contains(i.id)){removed.insert(i.id);more=true;}}
    auto entries=m_items;entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& i){return removed.contains(i.id);}),entries.end());return commit(entries);
}
QVector<PromptLibraryItem> PromptLibrary::children(const QString& parent) const {QVector<PromptLibraryItem> result;for(const auto& i:m_items)if(i.parent==parent)result<<i;std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.folder!=b.folder?a.folder:QString::localeAwareCompare(a.name,b.name)<0;});return result;}
QByteArray PromptLibrary::exportCatalog(const QString& id) const {
    std::function<QJsonObject(const PromptLibraryItem&)> encode=[&](const auto& i){QJsonObject o{{"name",i.name},{"type",i.folder?"folder":"prompt"}};if(i.folder){QJsonArray kids;for(const auto& c:children(i.id))kids.append(encode(c));o["children"]=kids;}else o["content"]=i.content;return o;};
    QJsonObject root;if(id.isEmpty()){QJsonArray kids;for(const auto& i:children())kids.append(encode(i));root={{"name","Library"},{"type","folder"},{"children",kids}};}else for(const auto& i:m_items)if(i.id==id)root=encode(i);
    return root.isEmpty()?QByteArray{}:QJsonDocument(QJsonObject{{"appName","Prompt_modifier"},{"catalogContext","library"},{"root",root}}).toJson();
}
bool PromptLibrary::importCatalog(const QByteArray& bytes,const QString& parent) {
    if(bytes.size()>16*1024*1024){m_error="Catalog exceeds 16 MB.";return false;}
    const auto root=QJsonDocument::fromJson(bytes).object();if(root["appName"]!="Prompt_modifier" || root["catalogContext"].toString("library")!="library" || !root["root"].isObject()){m_error="Unsupported prompt library catalog.";return false;}
    auto entries=m_items;bool ok=true;
    std::function<void(const QJsonObject&,QString,int)> parse=[&](const auto& o,QString folder,int depth){if(!ok)return;const auto type=o["type"].toString();if(depth>64 || entries.size()>=10000 || o["name"].toString().trimmed().isEmpty() || (type!="folder" && type!="prompt")){ok=false;return;}
        QString id=QUuid::createUuid().toString(QUuid::WithoutBraces);entries.push_back({id,folder,o["name"].toString(),o["content"].toString(),type=="folder"});
        if(type=="folder"){if(o.contains("children") && !o["children"].isArray()){ok=false;return;}for(const auto& child:o["children"].toArray()){if(!child.isObject()){ok=false;return;}parse(child.toObject(),id,depth+1);}}
    };parse(root["root"].toObject(),parent,0);if(!ok){m_error="Invalid prompt library structure.";return false;}return commit(entries);
}
}
