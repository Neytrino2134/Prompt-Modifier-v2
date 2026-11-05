#pragma once
#include "NodeEntity.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
namespace Canvas::ImageInputSources {
inline std::string key(const NodeEntity& n,bool b,bool live=false){return std::string(n.getKind()==NodeKind::ImageInput?"input_":"editor_")+(live?"linked_images_":"manual_images_")+(b?"b":"a");}
inline std::vector<std::string> read(const NodeEntity& n,const std::string& k){std::vector<std::string> out;for(const auto& v:QJsonDocument::fromJson(QByteArray::fromStdString(n.getProperty(k,"[]"))).array())out.push_back(v.toString().toStdString());return out;}
inline void store(NodeEntity& n,const std::string& k,const std::vector<std::string>& paths){QJsonArray a;for(const auto& p:paths)a.append(QString::fromStdString(p));const auto json=QJsonDocument(a).toJson(QJsonDocument::Compact).toStdString();if(n.getProperty(k,"")!=json)n.setProperty(k,json);}
inline std::vector<std::string> manual(const NodeEntity& n,bool b=false){
    if(n.getProperty(key(n,b),"missing")!="missing")return read(n,key(n,b));
    if(n.getKind()==NodeKind::ImageEditor&&n.getProperty(b?"editor_live_input_b":"editor_live_input_a","0")=="1")return {};
    auto out=n.getKind()==NodeKind::ImageInput?n.getBatchFiles():(b?n.getEditorInputImagesB():n.getEditorInputImages());
    const auto fallback=b?n.getImagePathB():n.getImagePathA();if(out.empty()&&!fallback.empty())out.push_back(fallback);return out;
}
inline int linkedCount(const NodeEntity& n,bool b=false){return int(read(n,key(n,b,true)).size());}
inline bool linked(const NodeEntity& n,int index,bool b=false){return index>=0&&index<linkedCount(n,b);}
inline void apply(NodeEntity& n,bool b=false){
    auto paths=manual(n,b);const auto live=read(n,key(n,b,true));
    paths.insert(paths.begin(),live.begin(),live.end());
    if(n.getKind()==NodeKind::ImageEditor&&paths.size()>64)paths.resize(64);
    const auto old=n.getKind()==NodeKind::ImageInput?n.getBatchFiles():(b?n.getEditorInputImagesB():n.getEditorInputImages());
    if(paths!=old){
        if(n.getKind()==NodeKind::ImageInput){n.setBatchFiles(paths);n.setGeneratedSlicePaths({});n.setProperty("input_revision",std::to_string(QString::fromStdString(n.getProperty("input_revision","0")).toULongLong()+1));}
        else if(b){
            std::vector<bool> checked;for(int i=0;i<int(old.size());++i)checked.push_back(n.isEditorInputChecked(i,true));
            n.setEditorInputImagesB(paths);
            for(int i=0;i<int(paths.size());++i){const auto found=std::find(old.begin(),old.end(),paths[i]);n.setEditorInputChecked(i,found==old.end()?true:checked[found-old.begin()],true);}
        }else {
            std::vector<bool> checked;for(int i=0;i<int(old.size());++i)checked.push_back(n.isEditorInputChecked(i));
            n.setEditorInputImages(paths);
            for(int i=0;i<int(paths.size());++i){const auto found=std::find(old.begin(),old.end(),paths[i]);n.setEditorInputChecked(i,found==old.end()?true:checked[found-old.begin()]);}
        }
    }
    if(n.getKind()==NodeKind::ImageInput){const auto active=std::find(paths.begin(),paths.end(),n.getImagePathA());const int index=active!=paths.end()?int(active-paths.begin()):std::clamp(n.getSelectedBatchIndex(),0,std::max(0,int(paths.size())-1));if(index!=n.getSelectedBatchIndex())n.setSelectedBatchIndex(index);n.setImagePathA(paths.empty()?"":paths[index]);n.syncVisualOutputType();}
    else if(b)n.setImagePathB(paths.empty()?"":paths.front());else n.setImagePathA(paths.empty()?"":paths.front());
}
inline void setManual(NodeEntity& n,const std::vector<std::string>& paths,bool b=false){store(n,key(n,b),paths);apply(n,b);}
inline void setLinked(NodeEntity& n,const std::vector<std::string>& paths,bool b=false){store(n,key(n,b),manual(n,b));store(n,key(n,b,true),paths);apply(n,b);}
inline void append(NodeEntity& n,const std::vector<std::string>& paths,bool b=false){auto local=manual(n,b);for(const auto& p:paths)if(!p.empty()&&std::find(local.begin(),local.end(),p)==local.end())local.push_back(p);setManual(n,local,b);}
}
