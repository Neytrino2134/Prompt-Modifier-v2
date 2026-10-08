#pragma once
#include <QMimeData>
#include <QImage>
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
#include <functional>
#include <memory>

namespace Services::ImageDrop {
struct Sources { QImage image; QByteArray bytes; QList<QUrl> urls; };
inline QString mimeText(const QByteArray& bytes) {
    return bytes.contains('\0') && bytes.size()%2==0
        ? QString::fromUtf16(reinterpret_cast<const char16_t*>(bytes.constData()),bytes.size()/2) : QString::fromUtf8(bytes);
}
inline Sources extract(const QMimeData& mime) {
    Sources out;
    if(mime.hasImage())out.image=qvariant_cast<QImage>(mime.imageData());
    if(!out.image.isNull())return out;
    for(const auto& format:mime.formats())if(format.startsWith("image/") || format.contains("FileContents")) {
        const auto bytes=mime.data(format);
        QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);
        if(reader.canRead()) {out.bytes=bytes;return out;}
    }
    auto add=[&](QString text) {
        text=QTextDocumentFragment::fromHtml(text).toPlainText().trimmed();
        const QUrl url(text);
        if((url.scheme()=="http" || url.scheme()=="https" || url.scheme()=="data" || url.isLocalFile()) && !out.urls.contains(url))out.urls.append(url);
    };
    // An image may be wrapped in a link to an HTML page: prefer its src over href.
    const auto html=mime.html();
    const QRegularExpression imageTag(R"IMG(<img\b[^>]*\bsrc\s*=\s*(?:"([^"]+)"|'([^']+)'|([^\s>]+)))IMG",QRegularExpression::CaseInsensitiveOption);
    auto matches=imageTag.globalMatch(html);
    QUrl base;
    const QRegularExpression sourceHeader(R"(SourceURL:([^\r\n]+))");
    const auto source=sourceHeader.match(mimeText(mime.data("text/html")));
    if(source.hasMatch())base=QUrl(source.captured(1));
    else if(!mime.urls().isEmpty())base=mime.urls().first();
    while(matches.hasNext()) {
        const auto match=matches.next();QString src;
        for(int group=1;group<=3;++group)if(!match.captured(group).isEmpty()) {src=match.captured(group);break;}
        src=QTextDocumentFragment::fromHtml(src).toPlainText();
        add(base.resolved(QUrl(src)).toString());
    }
    if(out.urls.isEmpty())for(const auto& format:{"application/x-moz-file-promise-url","text/x-moz-url"})
        if(mime.hasFormat(format))add(mimeText(mime.data(format)).section('\n',0,0));
    if(out.urls.isEmpty())for(const auto& url:mime.urls())add(url.toString());
    if(out.urls.isEmpty() && mime.hasText())add(mime.text());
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
    if(!QList<QByteArray>{"png","jpg","webp","bmp","gif","tiff"}.contains(format))return {};
    if(!QDir().mkpath(directory))return {};
    const auto path=QDir(directory).filePath("web_image_"+QUuid::createUuid().toString(QUuid::WithoutBraces)+"."+QString::fromLatin1(format));
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())return {};
    return path;
}
// Returns immediately for HTTP(S); reply connections are scoped to the receiving canvas.
inline bool materialize(const QMimeData& mime,QObject* owner,std::function<void(QStringList)> ready,
                        std::function<void(QString)> failed,QString directory={}) {
    const auto sources=extract(mime);
    if(sources.image.isNull() && sources.bytes.isEmpty() && sources.urls.isEmpty())return false;
    if(directory.isEmpty())directory=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/dropped_images";
    if(!sources.image.isNull() || !sources.bytes.isEmpty()) {
        auto bytes=sources.bytes;
        if(bytes.isEmpty()) {QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);sources.image.save(&buffer,"PNG");}
        const auto path=store(bytes,directory);
        if(path.isEmpty())failed("Не удалось прочитать или сохранить перетаскиваемое изображение");else ready({path});
        return true;
    }
    struct Batch {QStringList paths;int pending=0;};
    auto batch=std::make_shared<Batch>();batch->paths.resize(sources.urls.size());
    QList<QPair<int,QUrl>> remote;
    for(int i=0;i<sources.urls.size();++i) {
        const auto url=sources.urls[i];
        if(url.isLocalFile()) {
            const QFileInfo file(url.toLocalFile());
            if(file.isFile() && QStringList{"png","jpg","jpeg","webp","bmp","gif","tiff"}.contains(file.suffix().toLower()))
                batch->paths[i]=file.absoluteFilePath();
        }
        else if(url.scheme()=="data")batch->paths[i]=store(dataImage(url),directory);
        else if(url.scheme()=="http" || url.scheme()=="https")remote.append({i,url});
    }
    auto finish=[batch,ready,failed]() {
        auto paths=batch->paths;paths.removeAll(QString());
        if(paths.isEmpty())failed("Не удалось загрузить изображение из приложения или браузера");else ready(paths);
    };
    batch->pending=remote.size();
    if(remote.isEmpty()) {finish();return true;}
    auto* manager=new QNetworkAccessManager(owner);
    for(const auto& item:remote) {
        QNetworkRequest request(item.second);request.setTransferTimeout(30000);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setRawHeader("User-Agent","Mozilla/5.0 PromptModifier2");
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
