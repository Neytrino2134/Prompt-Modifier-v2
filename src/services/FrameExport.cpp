#include "FrameExport.h"
#include "NotificationEvents.h"
#include "../canvas/NodeEntity.h"
#include <QFile>
#include <QBuffer>
#include <QSaveFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDataStream>
#include <QRegularExpression>
#include <limits>
#include <array>
namespace Services {
QVector<ExportFrame> exportFrames(const Canvas::NodeEntity& node,bool all) {
    QVector<ExportFrame> result;const auto& outputs=node.getEditorOutputImages();
    for(size_t i=0;i<outputs.size();++i)if(!outputs[i].empty() && (all || node.isEditorOutputChecked(int(i))))result.push_back({int(i)+1,QString::fromStdString(outputs[i])});
    if(outputs.empty() && !node.getOutputImagePath().empty() && (all || node.isEditorOutputChecked(0)))result.push_back({1,QString::fromStdString(node.getOutputImagePath())});
    return result;
}
static QString name(const ExportFrame& f){return QString("frame_%1.%2").arg(f.frame,4,10,QChar('0')).arg(QFileInfo(f.path).suffix().toLower());}
static QString validate(const QVector<ExportFrame>& frames){if(frames.isEmpty())return "No generated frames selected.";for(const auto& f:frames)if(!QFileInfo(f.path).isFile() || QFileInfo(f.path).suffix().isEmpty())return "Missing output image: "+f.path;return {};}
ExportResult exportFramesFolder(const QVector<ExportFrame>& frames,const QString& directory) {
    auto error=validate(frames);if(!error.isEmpty())return {0,error};int count=0;
    for(const auto& f:frames){auto target=QDir(directory).filePath(name(f));int suffix=1;while(QFile::exists(target))target=QDir(directory).filePath(QFileInfo(name(f)).completeBaseName()+QString("_%1.").arg(suffix++)+QFileInfo(f.path).suffix());
        if(!QFile::copy(f.path,target))return {count,"Could not export "+target};++count;} Notifications::fileSaved(directory,"Изображения успешно скачаны"); return {count,{}};
}
ExportResult exportFramesZip(const QVector<ExportFrame>& frames,const QString& destination,const QString& prefix,
                             const QString& manifestName) {
    auto error=validate(frames);if(!error.isEmpty())return {0,error};if(frames.size()>65534)return {0,"Too many ZIP entries."};
    QSaveFile file(destination);if(!file.open(QIODevice::WriteOnly))return {0,file.errorString()};QDataStream stream(&file);stream.setByteOrder(QDataStream::LittleEndian);
    struct Entry {QByteArray name;quint32 offset,crc,size;};QVector<Entry> entries;QJsonArray manifest;
    auto safePrefix=prefix.trimmed().left(96);
    safePrefix.replace(QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]")),"_");
    if(safePrefix.isEmpty())safePrefix="frame";
    const auto entryName=[&](const ExportFrame& frame){return frame.archiveName.isEmpty()?QString("%1_%2.%3").arg(safePrefix).arg(frame.frame,4,10,QChar('0')).arg(QFileInfo(frame.path).suffix().toLower()):frame.archiveName;};
    auto append=[&](QByteArray entryName,QIODevice& source)->bool {
        if(file.pos()>std::numeric_limits<quint32>::max())return false;
        Entry e{entryName,quint32(file.pos()),0,0};
        stream<<quint32(0x04034b50)<<quint16(20)<<quint16(0x808)<<quint16(0)<<quint16(0)<<quint16(0x21)<<quint32(0)<<quint32(0)<<quint32(0)<<quint16(entryName.size())<<quint16(0);file.write(entryName);
        static const auto crcTable=[] {std::array<quint32,256> table{};for(quint32 i=0;i<256;++i){auto value=i;for(int bit=0;bit<8;++bit)value=(value>>1)^((value&1)?0xedb88320u:0u);table[i]=value;}return table;}();
        quint32 crc=0xffffffff;quint64 size=0;while(!source.atEnd()){const auto bytes=source.read(64*1024);if(bytes.isEmpty())return false;size+=bytes.size();if(size>std::numeric_limits<quint32>::max() || file.pos()+bytes.size()>std::numeric_limits<quint32>::max())return false;
            for(unsigned char b:bytes)crc=(crc>>8)^crcTable[(crc^b)&0xff];if(file.write(bytes)!=bytes.size())return false;}
        e.crc=crc^0xffffffff;e.size=quint32(size);stream<<quint32(0x08074b50)<<e.crc<<e.size<<e.size;entries.push_back(e);return stream.status()==QDataStream::Ok;
    };
    for(const auto& frame:frames){QFile source(frame.path);const auto filename=entryName(frame);if(!source.open(QIODevice::ReadOnly) || !append(filename.toUtf8(),source))return {0,"Cannot read output or ZIP exceeds 4 GiB: "+frame.path};manifest.append(QJsonObject{{"frame",frame.frame},{"file",filename}});}
    QByteArray bytes=QJsonDocument(QJsonObject{{"format","PromptModifier2.Frames"},{"version",1},{"frames",manifest}}).toJson();
    QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);if(!append(manifestName.toUtf8(),buffer))return {0,"Cannot write ZIP manifest."};
    const auto start=file.pos();for(const auto& e:entries){stream<<quint32(0x02014b50)<<quint16(20)<<quint16(20)<<quint16(0x808)<<quint16(0)<<quint16(0)<<quint16(0x21)<<e.crc<<e.size<<e.size<<quint16(e.name.size())<<quint16(0)<<quint16(0)<<quint16(0)<<quint16(0)<<quint32(0)<<e.offset;file.write(e.name);}
    if(file.pos()>std::numeric_limits<quint32>::max())return {0,"ZIP exceeds 4 GiB."};const auto centralSize=file.pos()-start;
    stream<<quint32(0x06054b50)<<quint16(0)<<quint16(0)<<quint16(entries.size())<<quint16(entries.size())<<quint32(centralSize)<<quint32(start)<<quint16(0);
    if(stream.status()!=QDataStream::Ok || !file.commit())return {0,file.errorString()}; Notifications::fileSaved(destination,"ZIP-архив успешно сохранён"); return {int(frames.size()),{}};
}
}
