#include "services/SpeechTranscription.h"
#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QNetworkReply>
#include <QEventLoop>
#include <QTimer>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char* message) { if(!ok)throw std::runtime_error(message); }
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    try {
        const QByteArray pcm(3200,'\x12');const auto audio=Services::Speech::wav(pcm);
        check(audio.size()==3244 && audio.left(4)=="RIFF" && audio.mid(8,8)=="WAVEfmt " && audio.mid(36,4)=="data" && audio.mid(44)==pcm,"Invalid PCM WAV framing");
        const auto specialized=Services::Speech::payload("gemini-3.5-transcribe",audio);
        check(specialized["input"].toArray().size()==1 && !specialized["store"].toBool(),"Specialized transcription must use audio-only private input");
        const auto general=Services::Speech::payload("gemini-3.8-flash",audio);
        check(general["input"].toArray().size()==2,"Multimodal transcription instruction missing");
        check(QByteArray::fromBase64(specialized["input"].toArray()[0].toObject()["data"].toString().toLatin1())==audio,"Audio bytes lost during serialization");
        QTcpServer server;check(server.listen(QHostAddress::LocalHost),"Cannot start protocol fixture");
        QByteArray captured;
        QObject::connect(&server,&QTcpServer::newConnection,&server,[&]{
            auto* socket=server.nextPendingConnection();auto* bytes=new QByteArray;
            QObject::connect(socket,&QTcpSocket::disconnected,socket,[socket,bytes]{delete bytes;socket->deleteLater();});
            QObject::connect(socket,&QTcpSocket::readyRead,socket,[&,socket,bytes]{
                *bytes+=socket->readAll();const int split=bytes->indexOf("\r\n\r\n");if(split<0)return;
                int length=0;for(auto line:bytes->left(split).split('\n'))if(line.toLower().startsWith("content-length:"))length=line.mid(15).trimmed().toInt();
                if(bytes->size()<split+4+length)return;captured=*bytes;
                const QByteArray response=QJsonDocument(QJsonObject{{"status","completed"},{"steps",QJsonArray{
                    QJsonObject{{"type","input"},{"content",QJsonArray{QJsonObject{{"type","text"},{"text","ignored input"}}}}},
                    QJsonObject{{"type","model_output"},{"content",QJsonArray{QJsonObject{{"type","text"},{"text",QString::fromUtf8("Привет, мир")}}}}}
                }}}).toJson(QJsonDocument::Compact);
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "+QByteArray::number(response.size())+"\r\nConnection: close\r\n\r\n"+response);socket->disconnectFromHost();
            });
        });
        QNetworkAccessManager network;auto* reply=Services::Speech::post(network,"fixture-key","gemini-3.5-transcribe",audio,QUrl(QString("http://127.0.0.1:%1/v1beta/interactions").arg(server.serverPort())));
        QEventLoop loop;QTimer timeout;timeout.setSingleShot(true);QObject::connect(&timeout,&QTimer::timeout,&loop,&QEventLoop::quit);QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);timeout.start(5000);loop.exec();
        check(reply->isFinished() && reply->error()==QNetworkReply::NoError,"Transcription HTTP request failed");
        check(captured.startsWith("POST /v1beta/interactions HTTP/1.1") && captured.toLower().contains("x-goog-api-key: fixture-key"),"Transcription endpoint or authentication incorrect");
        const auto submitted=QJsonDocument::fromJson(captured.mid(captured.indexOf("\r\n\r\n")+4)).object();check(submitted==specialized,"Transport changed transcription payload");
        check(Services::Speech::text(QJsonDocument::fromJson(reply->readAll()).object())==QString::fromUtf8("Привет, мир"),"Transcription parser included input or lost Unicode");
        check(Services::Speech::text(QJsonObject{{"error",QJsonObject{{"message","denied"}}}}).isEmpty(),"API error was treated as transcript");
        delete reply;return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
