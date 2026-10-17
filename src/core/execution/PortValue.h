#pragma once
#include "../assets/AssetStore.h"
#include <QJsonObject>
#include <QJsonArray>
#include <QStringList>
#include <QVector>
#include <variant>

namespace Services {
struct MaskValue {AssetRef image;QString sourceAssetId;};
struct ComfyOpaqueValue {QString regionId,nodeId,type;int outputIndex{0};};
// This runtime contract is independent of persisted legacy numeric port types.
class PortValue {
public:
    using Images=QVector<AssetRef>;
    using Storage=std::variant<std::monostate,QString,Images,MaskValue,qint64,double,bool,QJsonObject,ComfyOpaqueValue>;
    PortValue()=default;
    PortValue(const QString& text):m_value(text) {}
    static PortValue typed(Storage data){PortValue value;value.m_value=std::move(data);return value;}
    static PortValue images(const QStringList& paths) {
        PortValue value;Images images;for(const auto& path:paths)images.push_back({{},path,{},{},0});value.m_value=images;return value;
    }
    static PortValue assets(const Images& images){PortValue value;value.m_value=images;return value;}
    static PortValue media(const QStringList& paths,const QString& type={}){return typed(QJsonObject{{"media",QJsonArray::fromStringList(paths)},{"mediaType",type}});}
    QString text() const {const auto* text=std::get_if<QString>(&m_value);return text?*text:QString();}
    bool isImages() const {return std::holds_alternative<Images>(m_value);}
    QStringList imagePaths() const {
        QStringList paths;if(const auto* images=std::get_if<Images>(&m_value))for(const auto& image:*images)paths<<image.path;return paths;
    }
    const Storage& data() const{return m_value;}
private:
    Storage m_value;
};
}
