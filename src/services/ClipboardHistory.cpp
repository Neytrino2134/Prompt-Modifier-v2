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
#include <QSet>
#include <QTimer>
#include <QThread>
#include <QThreadPool>
#include <QPointer>
#include <QBuffer>
#include <QImageReader>
#include <QUrl>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
namespace Services {
ClipboardHistory::ClipboardHistory(QString directory,bool watch,QObject* parent):QObject(parent),m_directory(directory) {
    if(m_directory.isEmpty())m_directory=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/ClipboardHub";
    QDir().mkpath(m_directory+"/images");
    QFile file(m_directory+"/history.json");
    if(file.exists()) {
        if(!file.open(QIODevice::ReadOnly)){m_writable=false;m_error=file.errorString();}
        else {QJsonParseError error;const auto json=QJsonDocument::fromJson(file.readAll(),&error);
            if(error.error!=QJsonParseError::NoError || !json.isObject() || !json.object()["entries"].isArray()){m_writable=false;m_error="Clipboard history is damaged; existing files were preserved.";}
            else {m_entries=json.object()["entries"].toArray();
                const auto settings=json.object()["retention"].toObject();
                m_maxEntries=qBound(50,settings.value("maxEntries").toInt(500),500);m_maxDays=qBound(1,settings.value("days").toInt(7),7);
            }
        }
    }
    file.close(); // Release the journal before startup retention replaces it.
    prune();
    auto* expiry=new QTimer(this);
    expiry->setObjectName("Clipboard.retention");expiry->setInterval(60000);
    connect(expiry,&QTimer::timeout,this,[this]{prune();});
    const auto updateExpiry=[this,expiry] {
        bool needed=false;
        for(const auto& value:m_entries) {
            const auto entry=value.toObject();
            if(!entry["pinned"].toBool()&&QDateTime::fromString(entry["timestamp"].toString(),Qt::ISODateWithMs).isValid()) {
                needed=true;break;
            }
        }
        if(needed&&!expiry->isActive())expiry->start();
        else if(!needed)expiry->stop();
    };
    connect(this,&ClipboardHistory::changed,this,updateExpiry);updateExpiry();
    if(watch)connect(QApplication::clipboard(),&QClipboard::dataChanged,this,[this]{
        if(m_processingClipboard)return;
        const QScopedValueRollback<bool> processing(m_processingClipboard,true);
#ifdef _WIN32
        const bool native=QApplication::platformName()!=QStringLiteral("offscreen");
        if(native && m_lastClipboardSequence==GetClipboardSequenceNumber())return;
#endif
        if(!m_restoring)ingestAsync(QApplication::clipboard()->mimeData());
#ifdef _WIN32
        // Reading delayed image formats can advance the sequence; latch after ingest.
        m_lastClipboardSequence=GetClipboardSequenceNumber();
#endif
    });
}
QString ClipboardHistory::filePath(const QJsonObject& entry) const {
    const auto name=entry["file"].toString();
    if(name.isEmpty() || QFileInfo(name).fileName()!=name)return {};
    return m_directory+"/images/"+name;
}
bool ClipboardHistory::persist() {
    if(!m_writable){emit failed(m_error);return false;}
    const auto bytes=QJsonDocument(QJsonObject{{"version",2},{"entries",m_entries},{"retention",QJsonObject{{"maxEntries",m_maxEntries},{"days",m_maxDays}}}}).toJson(QJsonDocument::Compact);
    for(int attempt=0;attempt<5;++attempt) {
        QSaveFile file(m_directory+"/history.json");
        if(!file.open(QIODevice::WriteOnly)){
            m_error=file.errorString();
            if(attempt==4){emit failed(m_error);return false;}
            QThread::msleep(5);
            continue;
        }
        if(file.write(bytes)!=bytes.size() || !file.commit()){
            m_error=file.errorString();
            if(attempt==4){emit failed(m_error);return false;}
            QThread::msleep(5);
            continue;
        }
        m_error.clear();return true;
    }
    return false;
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
    const auto next=retained(m_entries,QDateTime::currentDateTimeUtc());m_entries=before;
    return commitEntries(next,created);
}
void ClipboardHistory::ingestAsync(const QMimeData* data) {
    if(!data || !m_writable)return;
    if(!m_restoreToken.isEmpty() && data->data("application/x-promptmodifier-clipboard-origin")==m_restoreToken)return;
    if(data->hasText() && !data->text().isEmpty()) { // text is cheap: reuse the synchronous path
        QMimeData textOnly;textOnly.setText(data->text());if(data->hasHtml())textOnly.setHtml(data->html());
        ingest(&textOnly);
    }
    // Cheap capture on the GUI thread; no decoding of lazily provided images here.
    QByteArray bytes;QString extension,source;QImage image;
    for(const auto& format:QStringList{"image/png","image/jpeg","image/webp","image/bmp"})if(data->hasFormat(format)) {
        bytes=data->data(format);extension=format.mid(6);break;
    }
    if(bytes.isEmpty() && data->hasImage() && data->hasUrls()) {
        for(const auto& url:data->urls()) {
            const auto suffix=QFileInfo(url.toLocalFile()).suffix().toLower();
            if(url.isLocalFile() && QStringList{"png","jpg","jpeg","webp","bmp"}.contains(suffix) && QFile::exists(url.toLocalFile())) {
                source=url.toLocalFile();extension=suffix=="jpg"?"jpeg":suffix;break;
            }
        }
    }
    if(bytes.isEmpty() && source.isEmpty() && data->hasImage()) {
        const auto value=data->imageData();image=qvariant_cast<QImage>(value);if(image.isNull())image=qvariant_cast<QPixmap>(value).toImage();extension="png";
    }
    if(bytes.isEmpty() && source.isEmpty() && image.isNull())return;
    struct Result {bool ok=false;QString name,path,format,error;int width=0,height=0;qint64 size=0;};
    const QString directory=m_directory+"/images";const QString id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString eventId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString timestamp=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    const QPointer<ClipboardHistory> guard(this);
    QThreadPool::globalInstance()->start([=]() mutable {
        Result r;r.format=extension;
        if(!source.isEmpty()) {QFile file(source);if(file.open(QIODevice::ReadOnly))bytes=file.readAll();}
        QSize size;
        if(!bytes.isEmpty()) {QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);size=reader.size();if(!reader.canRead()||!size.isValid())bytes.clear();}
        if(bytes.isEmpty() && image.isNull()) {r.error="Cannot read clipboard image";}
        else {
            QDir().mkpath(directory);r.name=id+"."+extension;r.path=directory+"/"+r.name;
            QSaveFile file(r.path);bool ok=file.open(QIODevice::WriteOnly);
            if(ok)ok=bytes.isEmpty()?image.save(&file,"PNG"):file.write(bytes)==bytes.size();
            if(!ok||!file.commit())r.error="Cannot save clipboard image: "+file.errorString();
            else {r.ok=true;r.width=bytes.isEmpty()?image.width():size.width();r.height=bytes.isEmpty()?image.height():size.height();r.size=QFileInfo(r.path).size();}
        }
        if(!guard)return;
        QMetaObject::invokeMethod(guard.data(),[guard,r,id,eventId,timestamp] {
            if(!guard)return;
            if(!r.ok){if(!r.error.isEmpty()&&r.error!="Cannot read clipboard image"){guard->m_error=r.error;emit guard->failed(r.error);}return;}
            QJsonObject entry{{"id",id},{"event",eventId},{"type","image"},{"timestamp",timestamp},{"file",r.name},{"width",r.width},{"height",r.height},{"format",r.format},{"bytes",double(r.size)}};
            auto combined=guard->m_entries;combined.append(entry);
            const auto next=guard->retained(combined,QDateTime::currentDateTimeUtc());
            guard->commitEntries(next,QStringList{r.path});
        },Qt::QueuedConnection);
    });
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
bool ClipboardHistory::commitEntries(const QJsonArray& next,const QStringList& created) {
    const auto before=m_entries;m_entries=next;
    if(!persist()){m_entries=before;for(const auto& path:created)QFile::remove(path);return false;}
    QSet<QString> keep;for(const auto& value:next){const auto path=filePath(value.toObject());if(!path.isEmpty())keep.insert(path);}
    for(const auto& value:before){const auto path=filePath(value.toObject());if(!path.isEmpty() && !keep.contains(path))QFile::remove(path);}
    for(const auto& path:created)if(!keep.contains(path))QFile::remove(path);
    emit changed();return true;
}
QJsonArray ClipboardHistory::retained(const QJsonArray& entries,const QDateTime& now) const {
    const auto oldest=now.addDays(-m_maxDays);int pins=0;
    for(const auto& value:entries)if(value.toObject()["pinned"].toBool())++pins;
    int remaining=qMax(0,m_maxEntries-pins);QJsonArray result;
    for(int i=entries.size()-1;i>=0;--i){const auto entry=entries[i].toObject();
        if(entry["pinned"].toBool()){result.prepend(entry);continue;}
        const auto time=QDateTime::fromString(entry["timestamp"].toString(),Qt::ISODateWithMs);
        if(time.isValid() && time<oldest)continue;
        if(remaining>0){result.prepend(entry);--remaining;}
    }
    return result;
}
bool ClipboardHistory::prune(const QDateTime& now) {
    const auto next=retained(m_entries,now);if(next==m_entries)return true;
    return commitEntries(next);
}
bool ClipboardHistory::setRetention(int maxEntries,int days) {
    const int oldCount=m_maxEntries,oldDays=m_maxDays;m_maxEntries=qBound(50,maxEntries,500);m_maxDays=qBound(1,days,7);
    if(!commitEntries(retained(m_entries,QDateTime::currentDateTimeUtc()))){m_maxEntries=oldCount;m_maxDays=oldDays;return false;}
    emit retentionChanged();return true;
}
bool ClipboardHistory::setPinned(const QString& id,bool pinned) {
    auto next=m_entries;
    for(int i=0;i<next.size();++i){auto entry=next[i].toObject();if(entry["id"]!=id)continue;
        entry["pinned"]=pinned;next[i]=entry;return commitEntries(retained(next,QDateTime::currentDateTimeUtc()));
    }
    return false;
}
bool ClipboardHistory::clear() {return commitEntries({});}
bool ClipboardHistory::remove(const QStringList& ids) {
    QJsonArray kept;for(const auto& value:m_entries)if(!ids.contains(value.toObject()["id"].toString()))kept.append(value);
    if(kept.size()==m_entries.size())return false;return commitEntries(kept);
}
}
