#include "ClipboardHistory.h"
#include <QApplication>
#include <QClipboard>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QUuid>
#include <QImage>
#include <QPixmap>
#include <QScopedValueRollback>
namespace Services {
ClipboardHistory::ClipboardHistory(QString directory,bool watch,QObject* parent):QObject(parent),m_directory(directory) {
    if(m_directory.isEmpty())m_directory=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/ClipboardHub";
    QDir().mkpath(m_directory+"/images");
    QFile file(m_directory+"/history.json");
    if(file.exists()) {
        if(!file.open(QIODevice::ReadOnly)){m_writable=false;m_error=file.errorString();}
        else {QJsonParseError error;const auto json=QJsonDocument::fromJson(file.readAll(),&error);
            if(error.error!=QJsonParseError::NoError || !json.isObject() || !json.object()["entries"].isArray()){m_writable=false;m_error="Clipboard history is damaged; existing files were preserved.";}
            else m_entries=json.object()["entries"].toArray();
        }
    }
    if(watch)connect(QApplication::clipboard(),&QClipboard::dataChanged,this,[this]{if(!m_restoring)ingest(QApplication::clipboard()->mimeData());});
}
QString ClipboardHistory::filePath(const QJsonObject& entry) const {
    const auto name=entry["file"].toString();
    if(name.isEmpty() || QFileInfo(name).fileName()!=name)return {};
    return m_directory+"/images/"+name;
}
bool ClipboardHistory::persist() {
    if(!m_writable){emit failed(m_error);return false;}
    QSaveFile file(m_directory+"/history.json");
    if(!file.open(QIODevice::WriteOnly)){m_error=file.errorString();emit failed(m_error);return false;}
    const auto bytes=QJsonDocument(QJsonObject{{"version",1},{"entries",m_entries}}).toJson(QJsonDocument::Compact);
    if(file.write(bytes)!=bytes.size() || !file.commit()){m_error=file.errorString();emit failed(m_error);return false;}
    m_error.clear();return true;
}
bool ClipboardHistory::ingest(const QMimeData* data) {
    if(!data || !m_writable)return false;
    if(!m_restoreToken.isEmpty() && data->data("application/x-promptmodifier-clipboard-origin")==m_restoreToken)return false;
    const auto before=m_entries;QStringList created;
    const auto timestamp=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    const auto eventId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto base=[&](const QString& type){return QJsonObject{{"id",QUuid::createUuid().toString(QUuid::WithoutBraces)},{"event",eventId},{"type",type},{"timestamp",timestamp}};};
    if(data->hasText() && !data->text().isEmpty()) {
        auto entry=base("text");entry["text"]=data->text();if(data->hasHtml())entry["html"]=data->html();m_entries.append(entry);
    }
    QByteArray bytes;QString extension;QImage image;
    for(const auto& format:QStringList{"image/png","image/jpeg","image/webp","image/bmp"})if(data->hasFormat(format)) {
        const auto original=data->data(format);const auto decoded=QImage::fromData(original);
        if(!decoded.isNull()){image=decoded;bytes=original;extension=format.mid(6);break;}
    }
    if(image.isNull() && data->hasImage()) {
        const auto value=data->imageData();image=qvariant_cast<QImage>(value);if(image.isNull())image=qvariant_cast<QPixmap>(value).toImage();extension="png";
    }
    if(!image.isNull()) {
        auto entry=base("image");const auto name=entry["id"].toString()+"."+extension;const auto path=m_directory+"/images/"+name;
        QSaveFile file(path);bool ok=file.open(QIODevice::WriteOnly);
        if(ok)ok=bytes.isEmpty()?image.save(&file,"PNG"):file.write(bytes)==bytes.size();
        if(!ok || !file.commit()){m_error="Cannot save clipboard image: "+file.errorString();m_entries=before;emit failed(m_error);return false;}
        created.append(path);entry["file"]=name;entry["width"]=image.width();entry["height"]=image.height();entry["format"]=extension;entry["bytes"]=QFileInfo(path).size();m_entries.append(entry);
    }
    if(m_entries.size()==before.size())return false;
    if(!persist()){m_entries=before;for(const auto& path:created)QFile::remove(path);return false;}
    emit changed();return true;
}
bool ClipboardHistory::restore(const QString& id) {
    for(const auto& value:m_entries) {const auto entry=value.toObject();if(entry["id"]!=id)continue;
        auto* data=new QMimeData;
        if(entry["type"]=="text"){data->setText(entry["text"].toString());if(entry.contains("html"))data->setHtml(entry["html"].toString());}
        else {QFile file(filePath(entry));if(!file.open(QIODevice::ReadOnly)){delete data;return false;}const auto bytes=file.readAll();const auto image=QImage::fromData(bytes);if(image.isNull()){delete data;return false;}data->setImageData(image);data->setData("image/"+entry["format"].toString(),bytes);}
        m_restoreToken=QUuid::createUuid().toByteArray();data->setData("application/x-promptmodifier-clipboard-origin",m_restoreToken);
        QScopedValueRollback<bool> guard(m_restoring,true);QApplication::clipboard()->setMimeData(data);return true;
    }
    return false;
}
bool ClipboardHistory::remove(const QStringList& ids) {
    const auto before=m_entries;QJsonArray kept;QStringList files;
    for(const auto& value:m_entries){const auto entry=value.toObject();if(ids.contains(entry["id"].toString())){const auto path=filePath(entry);if(!path.isEmpty())files.append(path);}else kept.append(entry);}
    if(kept.size()==before.size())return false;
    m_entries=kept;if(!persist()){m_entries=before;return false;}
    for(const auto& path:files)QFile::remove(path);emit changed();return true;
}
}
