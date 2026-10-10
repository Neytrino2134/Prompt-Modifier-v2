#pragma once
#include <QByteArray>
#include <QIODevice>
#include <QStringList>
#include <QDataStream>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
namespace Services::Speech {
inline QByteArray wav(const QByteArray& pcm) {
    QByteArray data;QDataStream stream(&data,QIODevice::WriteOnly);stream.setByteOrder(QDataStream::LittleEndian);
    stream.writeRawData("RIFF",4);stream<<quint32(pcm.size()+36);stream.writeRawData("WAVEfmt ",8);stream<<quint32(16)<<quint16(1)<<quint16(1)<<quint32(16000)<<quint32(32000)<<quint16(2)<<quint16(16);stream.writeRawData("data",4);stream<<quint32(pcm.size());stream.writeRawData(pcm.constData(),int(pcm.size()));return data;
}
inline QJsonObject payload(QString model,const QByteArray& audio) {
    QJsonArray input;
    if(model!="gemini-3.5-transcribe")input.append(QJsonObject{{"type","text"},{"text","Transcribe the speech exactly in its original language. Return only the spoken text, without commentary or timestamps."}});
    input.append(QJsonObject{{"type","audio"},{"data",QString::fromLatin1(audio.toBase64())},{"mime_type","audio/wav"}});
    return {{"model",model},{"input",input},{"store",false}};
}
inline QNetworkReply* post(QNetworkAccessManager& network,const QString& key,const QString& model,const QByteArray& audio,const QUrl& endpoint=QUrl("https://generativelanguage.googleapis.com/v1beta/interactions")) {
    QNetworkRequest request(endpoint);request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");request.setRawHeader("x-goog-api-key",key.toUtf8());request.setTransferTimeout(90000);
    return network.post(request,QJsonDocument(payload(model,audio)).toJson(QJsonDocument::Compact));
}
inline QString text(const QJsonObject& response) {
    QStringList result;
    for(const auto& step:response.value("steps").toArray())if(step.toObject().value("type")=="model_output")for(const auto& content:step.toObject().value("content").toArray())if(content.toObject().value("type")=="text")result<<content.toObject().value("text").toString();
    return result.join("\n").trimmed();
}
}
