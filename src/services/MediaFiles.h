#pragma once
#include "canvas/NodeEntity.h"
#include "core/text/DataReaderNodeState.h"
#include <QFileInfo>
#include <QUrl>
#include <QJsonArray>
#include <QJsonDocument>
namespace Services::MediaFiles {
inline bool audio(const QString& path){return QStringList{"mp3","wav","flac","ogg","oga","opus","aac","m4a","aiff","aif","wma","alac"}.contains(QFileInfo(QUrl(path).isLocalFile()?QUrl(path).toLocalFile():path).suffix().toLower());}
inline bool supported(const QString& path){return audio(path)||QStringList{"mp4","m4v","mov","mkv","webm","avi","wmv","mpg","mpeg","m2ts","mts","ts","ogv","3gp","flv"}.contains(QFileInfo(path).suffix().toLower());}
inline QStringList local(const Canvas::NodeEntity& node) {
    QStringList result;
    if(node.getKind()==Canvas::NodeKind::DataReader){for(const auto& p:Core::Text::DataReaderNodeState::fromNode(node).mediaFiles)result<<QString::fromStdString(p);return result;}
    for(const auto& v:QJsonDocument::fromJson(QString::fromStdString(node.getProperty("media_files","[]")).toUtf8()).array())if(!v.toString().isEmpty())result<<v.toString();
    if(result.isEmpty()&&!node.getImagePathA().empty()&&supported(QString::fromStdString(node.getImagePathA())))result<<QString::fromStdString(node.getImagePathA());
    if(result.isEmpty()){const auto legacy=QJsonDocument::fromJson(QString::fromStdString(node.getProperty("react_original_node",node.getContentText())).toUtf8()).object();if(!legacy["src"].toString().isEmpty())result<<legacy["src"].toString();}
    return result;
}
inline QStringList paths(const Canvas::NodeEntity& node){auto result=local(node);for(const auto& v:QJsonDocument::fromJson(QString::fromStdString(node.getProperty("media_live_files","[]")).toUtf8()).array())if(!v.toString().isEmpty())result<<v.toString();return result;}
inline void save(Canvas::NodeEntity& node,const QStringList& paths) {
    if(node.getKind()==Canvas::NodeKind::DataReader){auto state=Core::Text::DataReaderNodeState::fromNode(node);state.mediaFiles.clear();for(const auto& p:paths)state.mediaFiles.push_back(p.toStdString());state.mediaUrl=paths.isEmpty()?"":paths.first().toStdString();state.saveToNode(node);}
    else node.setProperty("media_files",QJsonDocument(QJsonArray::fromStringList(paths)).toJson(QJsonDocument::Compact).toStdString());
    node.markDirty();
}
inline QString filter(){return "Media (*.mp4 *.mkv *.webm *.mov *.avi *.m4v *.wmv *.mpg *.mpeg *.ts *.m2ts *.mp3 *.wav *.flac *.ogg *.opus *.aac *.m4a *.aiff *.wma);;All files (*)";}
}
