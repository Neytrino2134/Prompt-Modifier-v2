#include "services/ClipboardHistory.h"
#include <QApplication>
#include <QClipboard>
#include <QTemporaryDir>
#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QJsonObject>
#include <iostream>
#include <stdexcept>
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv){QApplication app(argc,argv);try {
    QTemporaryDir dir;Services::ClipboardHistory history(dir.path(),false);
    QMimeData text;text.setText(QString::fromUtf8("Полный текст\nSecond line"));text.setHtml("<b>Full text</b>");check(history.ingest(&text),"ingest text");check(history.ingest(&text),"each copy is retained even if identical");
    QImage original(640,480,QImage::Format_ARGB32);original.fill(QColor(11,34,78));original.setPixelColor(500,300,QColor(240,180,55));QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);original.save(&buffer,"PNG");
    QMimeData image;image.setData("image/png",bytes);check(history.ingest(&image),"ingest original image MIME");
    const auto entry=history.entries().last().toObject();QFile saved(history.filePath(entry));check(saved.open(QIODevice::ReadOnly)&&saved.readAll()==bytes,"image bytes are preserved exactly");saved.close();
    Services::ClipboardHistory reopened(dir.path(),false);check(reopened.entries().size()==3,"history survives restart");
    check(reopened.restore(entry["id"].toString()),"restore image");check(QApplication::clipboard()->image().size()==original.size()&&QApplication::clipboard()->image().pixelColor(500,300)==original.pixelColor(500,300),"restore original resolution and pixels");
    const auto textEntry=reopened.entries()[0].toObject();check(reopened.restore(textEntry["id"].toString()),"restore text");check(QApplication::clipboard()->text()==text.text()&&QApplication::clipboard()->mimeData()->html()==text.html(),"full text and HTML survive restore");
    check(reopened.remove({entry["id"].toString()})&&!QFile::exists(history.filePath(entry)),"explicit delete removes original after journal commits");
    Services::ClipboardHistory again(dir.path(),false);check(again.entries().size()==2,"deletion persists");
    QMimeData raster;raster.setImageData(original);check(again.ingest(&raster),"capture Qt raster images");const auto rasterEntry=again.entries().last().toObject();check(QImage(again.filePath(rasterEntry)).size()==original.size(),"raster image stays full size");
    QTemporaryDir watchedDir;Services::ClipboardHistory watched(watchedDir.path(),true);QApplication::clipboard()->setText("System clipboard event");app.processEvents();check(watched.entries().size()==1,"system clipboard change is recorded");check(watched.restore(watched.entries()[0].toObject()["id"].toString()),"restore watched entry");app.processEvents();check(watched.entries().size()==1,"restoring hub entry does not duplicate itself");
    QMetaObject::invokeMethod(QApplication::clipboard(),"dataChanged",Qt::QueuedConnection);app.processEvents();check(watched.entries().size()==1,"delayed clipboard notification does not duplicate restored text");
    QApplication::clipboard()->setText("System clipboard event");app.processEvents();check(watched.entries().size()==2,"new external copy of identical text remains a history event");
    check(watched.ingest(&image),"watched image fixture");const auto watchedImage=watched.entries().last().toObject();const auto count=watched.entries().size();check(watched.restore(watchedImage["id"].toString()),"restore watched image");
    QMetaObject::invokeMethod(QApplication::clipboard(),"dataChanged",Qt::QueuedConnection);app.processEvents();check(watched.entries().size()==count && QApplication::clipboard()->image().size()==original.size(),"restored full-size image stays out of history after delayed notifications");
    QTemporaryDir damaged;QFile broken(damaged.filePath("history.json"));check(broken.open(QIODevice::WriteOnly),"broken fixture");broken.write("broken journal");broken.close();Services::ClipboardHistory protectedHistory(damaged.path(),false);check(!protectedHistory.ingest(&text),"corrupt journal remains protected");broken.open(QIODevice::ReadOnly);check(broken.readAll()=="broken journal","corrupt journal bytes untouched");
    std::cout<<"PASS clipboard persistence, original images, text, restore, deletion, monitoring, corruption protection\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<"\n";return 1;}}
