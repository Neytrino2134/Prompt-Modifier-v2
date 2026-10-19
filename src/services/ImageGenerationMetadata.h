#pragma once
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QSaveFile>
#include <QtEndian>
namespace Services {
// Insert UTF-8 iTXt without decoding/recompressing the original PNG pixels.
inline bool embedPngGenerationMetadata(QByteArray& png,const QJsonObject& metadata){
    if(!png.startsWith(QByteArray::fromHex("89504e470d0a1a0a")))return true;
    qsizetype end=8;
    while(end+12<=png.size()){
        const auto length=qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(png.constData()+end));
        if(quint64(length)+12>quint64(png.size()-end))return false;
        if(png.mid(end+4,4)=="IEND")break;
        end+=qsizetype(length)+12;
    }
    if(end+12>png.size())return false;
    QByteArray payload("PromptModifier");payload.append(QByteArray(5,'\0'));
    payload+=QJsonDocument(metadata).toJson(QJsonDocument::Compact);
    QByteArray chunk(4,'\0');qToBigEndian<quint32>(quint32(payload.size()),reinterpret_cast<uchar*>(chunk.data()));
    chunk+="iTXt";chunk+=payload;
    quint32 crc=0xffffffffu;
    for(qsizetype i=4;i<chunk.size();++i){crc^=quint8(chunk[i]);for(int bit=0;bit<8;++bit)crc=(crc>>1)^((crc&1)?0xedb88320u:0u);}
    QByteArray checksum(4,'\0');qToBigEndian<quint32>(crc^0xffffffffu,reinterpret_cast<uchar*>(checksum.data()));chunk+=checksum;
    png.insert(end,chunk);return true;
}
inline bool embedPngGenerationMetadata(const QString& path,const QJsonObject& metadata){
    QFile input(path);if(!input.open(QIODevice::ReadOnly))return false;
    if(input.peek(8)!=QByteArray::fromHex("89504e470d0a1a0a"))return true;
    auto bytes=input.readAll();input.close();if(!embedPngGenerationMetadata(bytes,metadata))return false;
    QSaveFile output(path);return output.open(QIODevice::WriteOnly)&&output.write(bytes)==bytes.size()&&output.commit();
}
inline QJsonObject imageGenerationMetadata(const QString& path){
    QImageReader reader(path);
    auto result=QJsonDocument::fromJson(reader.text("PromptModifier").toUtf8()).object();
    for(const auto* key:{"prompt","model","resolution","quality","aspectRatio"}){
        const auto value=reader.text(key);
        if(!value.isEmpty())result[key]=value;
    }
    return result;
}
}
