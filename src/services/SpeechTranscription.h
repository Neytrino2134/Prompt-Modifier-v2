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
#include <QNetworkReply>
#include <QHttpMultiPart>
namespace Services::Speech {
inline bool isOpenAI(const QString& model) {return model.startsWith("gpt-") || model=="whisper-1";}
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
inline QNetworkReply* post(QNetworkAccessManager& network,const QString& key,const QString& model,const QByteArray& audio,const QUrl& endpoint={}) {
    QNetworkRequest request(endpoint.isEmpty()?QUrl(isOpenAI(model)?"https://api.openai.com/v1/audio/transcriptions":"https://generativelanguage.googleapis.com/v1beta/interactions"):endpoint);
    request.setTransferTimeout(90000);
    if(isOpenAI(model)) {
        request.setRawHeader("Authorization","Bearer "+key.toUtf8());
        auto* form=new QHttpMultiPart(QHttpMultiPart::FormDataType);
        QHttpPart modelPart;modelPart.setHeader(QNetworkRequest::ContentDispositionHeader,"form-data; name=\"model\"");modelPart.setBody(model.toUtf8());form->append(modelPart);
        QHttpPart file;file.setHeader(QNetworkRequest::ContentDispositionHeader,"form-data; name=\"file\"; filename=\"dictation.wav\"");file.setHeader(QNetworkRequest::ContentTypeHeader,"audio/wav");file.setBody(audio);form->append(file);
        auto* reply=network.post(request,form);form->setParent(reply);return reply;
    }
    request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");request.setRawHeader("x-goog-api-key",key.toUtf8());
    return network.post(request,QJsonDocument(payload(model,audio)).toJson(QJsonDocument::Compact));
}
inline QString text(const QJsonObject& response) {
    if(response.contains("error"))return {};
    if(response.value("text").isString())return response.value("text").toString().trimmed();
    QStringList result;
    for(const auto& step:response.value("steps").toArray())if(step.toObject().value("type")=="model_output")for(const auto& content:step.toObject().value("content").toArray())if(content.toObject().value("type")=="text")result<<content.toObject().value("text").toString();
    return result.join("\n").trimmed();
}
}
