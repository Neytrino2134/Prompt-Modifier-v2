#pragma once
#include "NodeEntity.h"
#include <QCryptographicHash>
namespace Canvas::ImageInputOutputSelection {
inline std::string key(const std::string& path){return "input_output_enabled_"+QCryptographicHash::hash(QByteArray::fromStdString(path),QCryptographicHash::Sha256).toHex().toStdString();}
inline bool enabled(const NodeEntity& node,const std::string& path){return node.getProperty(key(path),"1")!="0";}
inline void toggle(NodeEntity& node,const std::string& path){node.setProperty(key(path),enabled(node,path)?"0":"1");}
}
