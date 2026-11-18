#pragma once
#include <QMimeData>
#include <QImage>
#include <QPixmap>
#include <QImageReader>
#include <QBuffer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QStandardPaths>
#include <QSaveFile>
#include <QDir>
#include <QFileInfo>
#include <QUuid>
#include <QThreadPool>
#include <QPointer>
#include <functional>
#include <memory>

namespace Services::ImageDrop {
struct Sources { QImage image; QByteArray bytes; QList<QUrl> urls; QUrl referrer; bool privateUrl=false; };
inline QString mimeText(const QByteArray& bytes) {
    const bool utf16=bytes.startsWith(QByteArray::fromHex("fffe")) || (bytes.size()>3&&bytes[1]=='\0'&&bytes[3]=='\0');
    QString text=utf16 && bytes.size()%2==0
        ? QString::fromUtf16(reinterpret_cast<const char16_t*>(bytes.constData()),bytes.size()/2) : QString::fromUtf8(bytes);
    while(text.endsWith(QChar(0)))text.chop(1);
    return text.trimmed();
}
inline bool canAccept(const QMimeData& mime) {
    if(mime.hasUrls()||mime.hasImage()||mime.hasHtml()||mime.hasText())return true;
    for(const auto& format:mime.formats()) {
        const auto name=format.toLower();
        if(name.startsWith("image/")||name.contains("filecontents")||name.contains("filegroupdescriptor")||name.contains("downloadurl")||name.contains("uniformresourcelocator")||name.contains("filename")||name.contains("html format")||name.contains("moz-url")||name.contains("file-promise-url"))return true;
    }
    return false;
}
inline Sources extract(const QMimeData& mime) {
    Sources out;
    auto add=[&](QString text) {
        text=text.trimmed();while(text.endsWith(QChar(0)))text.chop(1);
        QUrl url(text);
        if(QFileInfo(text).isAbsolute() && QFileInfo(text).isFile())url=QUrl::fromLocalFile(text);
        const auto scheme=url.scheme().toLower();
        if(scheme=="blob")out.privateUrl=true;
        if((scheme=="http"||scheme=="https"||scheme=="data"||url.isLocalFile())&&!out.urls.contains(url))out.urls.append(url);
    };
    // Original encoded data takes precedence over the secondary clipboard bitmap.
    bool virtualFile=false;
    for(const auto& format:mime.formats()) {
        const auto name=format.toLower();virtualFile|=name.contains("filegroupdescriptor");
        if(name.startsWith("image/")||name.contains("filecontents")) {
            const auto bytes=mime.data(format);if(bytes.isEmpty()||bytes.size()>64*1024*1024)continue;
            QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);
            if(reader.canRead()){out.bytes=bytes;return out;}
        }
    }
    if(virtualFile) {
        const auto bytes=mime.data("application/x-qt-windows-mime;value=\"FileContents\";index=0");
        QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);
        if(bytes.size()<=64*1024*1024&&reader.canRead()){out.bytes=bytes;return out;}
    }
    if(mime.hasImage()) {
        const auto data=mime.imageData();out.image=qvariant_cast<QImage>(data);
        if(out.image.isNull()&&data.canConvert<QPixmap>())out.image=qvariant_cast<QPixmap>(data).toImage();
    }
    QString html=mime.html();
    for(const auto& format:mime.formats()) {
        const auto name=format.toLower();
        if(name.contains("html format")){const auto raw=mimeText(mime.data(format));if(html.isEmpty())html=raw;const auto match=QRegularExpression("SourceURL:([^\\r\\n]+)").match(raw);if(match.hasMatch())out.referrer=QUrl(match.captured(1).trimmed());}
        if(name.contains("downloadurl")) {
            const auto raw=mimeText(mime.data(format));const int first=raw.indexOf(':'),second=raw.indexOf(':',first+1);
            if(first>0&&second>first)add(raw.mid(second+1));
        } else if(name.contains("uniformresourcelocator")||name.contains("file-promise-url")||name.contains("moz-url"))add(mimeText(mime.data(format)).section('\n',0,0));
        else if(name.contains("filename"))add(mimeText(mime.data(format)));
    }
    QUrl base=out.referrer;
    const auto source=QRegularExpression("SourceURL:([^\\r\\n]+)").match(html);
    if(source.hasMatch())base=QUrl(source.captured(1).trimmed());
    if(base.isEmpty()&&!mime.urls().isEmpty())base=mime.urls().first();
    out.referrer=base;
    const QRegularExpression imageTag(R"IMG(<img\b[^>]*\bsrc\s*=\s*(?:"([^"]+)"|'([^']+)'|([^\s>]+)))IMG",QRegularExpression::CaseInsensitiveOption);
    auto matches=imageTag.globalMatch(html);
    while(matches.hasNext()) {
        const auto match=matches.next();QString src;
        for(int group=1;group<=3;++group)if(!match.captured(group).isEmpty()){src=match.captured(group);break;}
        src=QTextDocumentFragment::fromHtml(src).toPlainText();
        add(base.resolved(QUrl(src)).toString());
    }
    if(out.urls.isEmpty())for(const auto& url:mime.urls())add(url.toString());
    if(out.urls.isEmpty()&&mime.hasText())for(const auto& line:mime.text().split('\n'))add(line);
    return out;
}
inline QByteArray dataImage(const QUrl& url) {
    const auto encoded=url.toEncoded();const int comma=encoded.indexOf(',');
    if(comma<0 || !encoded.left(comma).startsWith("data:image/"))return {};
    return encoded.left(comma).contains(";base64") ? QByteArray::fromBase64(encoded.mid(comma+1))
        : QByteArray::fromPercentEncoding(encoded.mid(comma+1));
}
inline QString store(const QByteArray& bytes,const QString& directory) {
    if(bytes.isEmpty() || bytes.size()>64*1024*1024)return {};
    QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);
    if(!reader.canRead() || !reader.size().isValid())return {};
    auto format=reader.format().toLower();if(format=="jpeg")format="jpg";
    if(!QList<QByteArray>{"png","jpg","webp","bmp","gif","tiff","avif","heif","heic","ico","svg"}.contains(format))return {};
    if(!QDir().mkpath(directory))return {};
    const auto path=QDir(directory).filePath("web_image_"+QUuid::createUuid().toString(QUuid::WithoutBraces)+"."+QString::fromLatin1(format));
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())return {};
    return path;
}
// Returns immediately for HTTP(S); reply connections are scoped to the receiving canvas.
inline bool materialize(const QMimeData& mime,QObject* owner,std::function<void(QStringList)> ready,
                        std::function<void(QString)> failed,QString directory={}) {
    const auto sources=extract(mime);
    if(sources.image.isNull() && sources.bytes.isEmpty() && sources.urls.isEmpty()) {
        if(sources.privateUrl){failed("Приложение передало только внутреннюю blob-ссылку без данных изображения. Используйте копирование изображения или сохраните его в файл.");return true;}
        return false;
    }
    if(directory.isEmpty())directory=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/dropped_images";
    if((!sources.image.isNull() && sources.urls.isEmpty()) || !sources.bytes.isEmpty()) {
        // PNG encoding and the file write run in the background; the callbacks return on the owner's thread.
        const QPointer<QObject> guard(owner);
        QThreadPool::globalInstance()->start([guard,sources,directory,ready,failed] {
            auto bytes=sources.bytes;
            if(bytes.isEmpty()) {QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);sources.image.save(&buffer,"PNG");}
            const auto path=store(bytes,directory);
            if(!guard)return;
            QMetaObject::invokeMethod(guard.data(),[guard,path,ready,failed] {
                if(!guard)return;
                if(path.isEmpty())failed("Не удалось прочитать или сохранить перетаскиваемое изображение");else ready({path});
            },Qt::QueuedConnection);
        });
        return true;
    }
    struct Batch {QStringList paths;int pending=0;};
    auto batch=std::make_shared<Batch>();batch->paths.resize(sources.urls.size());
    QList<QPair<int,QUrl>> remote;
    for(int i=0;i<sources.urls.size();++i) {
        const auto url=sources.urls[i];
        if(url.isLocalFile()) {
            const QFileInfo file(url.toLocalFile());
            QImageReader reader(file.absoluteFilePath());
            if(file.isFile() && reader.canRead())
                batch->paths[i]=file.absoluteFilePath();
        }
        else if(url.scheme()=="data")batch->paths[i]=store(dataImage(url),directory);
        else if(url.scheme()=="http" || url.scheme()=="https")remote.append({i,url});
    }
    auto finish=[batch,ready,failed,directory,image=sources.image]() {
        auto paths=batch->paths;paths.removeAll(QString());
        if(paths.isEmpty()&&!image.isNull()) {QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);if(image.save(&buffer,"PNG")){const auto path=store(bytes,directory);if(!path.isEmpty())paths.append(path);}}
        if(paths.isEmpty())failed("Не удалось загрузить изображение из приложения или браузера");else ready(paths);
    };
    batch->pending=remote.size();
    if(remote.isEmpty()) {finish();return true;}
    auto* manager=new QNetworkAccessManager(owner);
    for(const auto& item:remote) {
        QNetworkRequest request(item.second);request.setTransferTimeout(30000);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setRawHeader("User-Agent","Mozilla/5.0 PromptModifier2");
        if(sources.referrer.scheme()=="http"||sources.referrer.scheme()=="https")request.setRawHeader("Referer",sources.referrer.adjusted(QUrl::RemoveUserInfo|QUrl::RemoveFragment).toEncoded());
        auto* reply=manager->get(request);
        QObject::connect(reply,&QNetworkReply::downloadProgress,owner,[reply](qint64 received,qint64 total) {
            if(received>64*1024*1024 || total>64*1024*1024)reply->abort();
        });
        QObject::connect(reply,&QNetworkReply::finished,owner,[reply,manager,batch,index=item.first,directory,finish]() {
            if(reply->error()==QNetworkReply::NoError)batch->paths[index]=store(reply->readAll(),directory);
            reply->deleteLater();if(--batch->pending==0) {finish();manager->deleteLater();}
        });
    }
    return true;
}
}
