#include "PasteAsFile.h"
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QMimeData>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

namespace ClipboardHubTool {
namespace {
// Brief card above the tray; the process quits when it closes.
int showNotice(const QString& text) {
    auto* notice=new QLabel(text,nullptr,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint|Qt::WindowDoesNotAcceptFocus);
    notice->setAttribute(Qt::WA_ShowWithoutActivating);
    notice->setAttribute(Qt::WA_DeleteOnClose);
    notice->setTextFormat(Qt::PlainText);
    notice->setStyleSheet("QLabel{background:#111c2b;color:#e2e8f0;border:1px solid #354b64;border-left:3px solid #f59e0b;border-radius:9px;padding:10px 14px;}");
    notice->adjustSize();
    if(auto* screen=QGuiApplication::primaryScreen()) {
        const QRect area=screen->availableGeometry();
        notice->move(area.right()-notice->width()-16,area.bottom()-notice->height()-16);
    }
    notice->show();
    QTimer::singleShot(2600,qApp,&QCoreApplication::quit);
    return qApp->exec();
}

#ifdef _WIN32
bool hasFormat(UINT format) {return IsClipboardFormatAvailable(format)!=FALSE;}
// Raw bytes of the registered "PNG" format: kept as-is, so alpha survives exactly.
QByteArray clipboardPng() {
    const UINT png=RegisterClipboardFormatW(L"PNG");
    if(!png||!hasFormat(png))return {};
    bool opened=false;
    for(int attempt=0;attempt<10&&!(opened=OpenClipboard(nullptr));++attempt)QThread::msleep(30);
    if(!opened)return {};
    QByteArray bytes;
    if(HANDLE data=GetClipboardData(png)) {
        if(const void* locked=GlobalLock(data)) {
            bytes=QByteArray(static_cast<const char*>(locked),qsizetype(GlobalSize(data)));
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return bytes.startsWith("\x89PNG")?bytes:QByteArray();
}
void selectInExplorer(const QString& folder,const QString& file) {
    // The desktop has no Explorer window to select in; a new window would only be noise.
    if(QFileInfo(folder)==QFileInfo(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)))return;
    const auto nativeFile=QDir::toNativeSeparators(file).toStdWString();
    SHChangeNotify(SHCNE_CREATE,SHCNF_PATHW|SHCNF_FLUSH,nativeFile.c_str(),nullptr);
    PIDLIST_ABSOLUTE folderId=ILCreateFromPathW(QDir::toNativeSeparators(folder).toStdWString().c_str());
    PIDLIST_ABSOLUTE fileId=ILCreateFromPathW(nativeFile.c_str());
    if(folderId&&fileId) {
        PCUITEMID_CHILD child=ILFindLastID(fileId);
        SHOpenFolderAndSelectItems(folderId,1,&child,OFASI_EDIT);
    }
    if(fileId)ILFree(fileId);
    if(folderId)ILFree(folderId);
}
#endif

// A link alone on the clipboard becomes an Internet shortcut instead of a text file.
bool isSingleLink(const QString& text) {
    if(text.isEmpty()||text.contains(QRegularExpression("\\s")))return false;
    const QUrl url(text,QUrl::StrictMode);
    const auto scheme=url.scheme().toLower();
    return url.isValid()&&!url.host().isEmpty()&&(scheme=="http"||scheme=="https"||scheme=="ftp");
}

QString writeUnique(const QString& folder,const QString& extension,const QByteArray& bytes,QString* error) {
    const QDir dir(folder);
    const auto base=QStringLiteral("Clipboard ")+QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss");
    for(int index=1;index<1000;++index) {
        const auto name=index==1?base+"."+extension:QStringLiteral("%1 (%2).%3").arg(base).arg(index).arg(extension);
        QFile file(dir.filePath(name));
        if(file.exists())continue;
        // NewOnly: never overwrite a file that appeared in the meantime.
        if(!file.open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
            if(file.exists())continue;
            if(error)*error=file.errorString();
            return {};
        }
        if(file.write(bytes)!=bytes.size()) {
            if(error)*error=file.errorString();
            file.close();file.remove();
            return {};
        }
        file.close();
        return file.fileName();
    }
    if(error)*error=QStringLiteral("Слишком много файлов с таким именем");
    return {};
}
}

int pasteClipboardAsFile(const QString& folder) {
    if(folder.isEmpty()||!QFileInfo(folder).isDir())return showNotice(QStringLiteral("Папка недоступна: ")+folder);
#ifdef _WIN32
    // Copied files are pasted by Explorer's own "Paste".
    if(hasFormat(CF_HDROP))return 0;
#endif
    QString extension;QByteArray bytes;
#ifdef _WIN32
    bytes=clipboardPng();
    if(!bytes.isEmpty())extension="png";
#endif
    const QMimeData* mime=QGuiApplication::clipboard()->mimeData();
    if(extension.isEmpty()&&mime&&mime->hasImage()) {
        // Qt reads CF_DIBV5 (with its alpha mask) before CF_DIB.
        const auto image=qvariant_cast<QImage>(mime->imageData());
        QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);
        if(!image.isNull()&&image.save(&buffer,"PNG"))extension="png";
        else bytes.clear();
    }
    if(extension.isEmpty()&&mime&&mime->hasText()&&!mime->text().isEmpty()) {
        const auto text=mime->text();
        const auto trimmed=text.trimmed();
        if(isSingleLink(trimmed)) {
            extension="url";
            // .url is an ANSI ini file: store the percent-encoded (ASCII) form.
            bytes="[InternetShortcut]\r\nURL="+QUrl(trimmed).toEncoded()+"\r\n";
        } else {
            extension="txt";
            bytes=text.toUtf8();
        }
    }
    if(extension.isEmpty()&&mime&&mime->hasHtml()&&!mime->html().trimmed().isEmpty()) {
        extension="html";
        bytes=mime->html().toUtf8();
    }
    if(extension.isEmpty())return showNotice(QStringLiteral("Буфер обмена пуст — нечего сохранять"));

    QString error;
    const auto path=writeUnique(folder,extension,bytes,&error);
    if(path.isEmpty())return showNotice(QStringLiteral("Не удалось сохранить файл: ")+error);
#ifdef _WIN32
    selectInExplorer(folder,path);
#endif
    return 0;
}
}
