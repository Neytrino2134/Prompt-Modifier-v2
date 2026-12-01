#pragma once
#include "BatchImageService.h"
#include "GeminiClient.h"
#include "ImageProcessing.h"
#include <QStandardPaths>
#include <QSaveFile>
#include <QFile>
#include <QDir>
#include <QImage>
#include <QUuid>
#include <QRegularExpression>
#include <QFileInfo>
#include <QJsonParseError>
#include <QCryptographicHash>
#include <algorithm>

namespace Services {
struct BatchImageService::ResponseBuffer {
    QList<QByteArray> chunks;
    qint64 size{0};
    bool oversized{false};

    void read(QNetworkReply* reply, qint64 limit) {
        if (oversized || !reply->bytesAvailable()) return;
        auto chunk = reply->readAll();
        size += chunk.size();
        if (size > limit) {
            oversized = true;
            reply->abort();
            return;
        }
        chunks.append(std::move(chunk));
    }

    QByteArray takeBytes() {
        if (chunks.size() == 1) return chunks.takeFirst();
        QByteArray bytes;
        bytes.reserve(size);
        for (auto& chunk : chunks) {
            bytes.append(chunk);
            chunk.clear();
        }
        return bytes;
    }
};
namespace {
QString batchAccount(const QString& key) {
    return QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex());
}
QString canonical(QString state) {
    return state.replace("JOB_STATE_", "BATCH_STATE_");
}
bool resource(const QString &name, const QString &prefix) {
    return QRegularExpression("^" + prefix + "/[a-zA-Z0-9._-]+$").match(name).hasMatch();
}
bool transient(QNetworkReply *r) {
    const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    return code == 0 || code == 429 || code >= 500;
}
QString message(QNetworkReply *r, const QJsonObject &body = {}) {
    return body["error"].toObject()["message"].toString(r->errorString());
}
BatchServiceOptions defaults() {
    BatchServiceOptions o;
    o.storagePath =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/batch-journal.json";
    o.outputDirectory = QDir::homePath() + "/PromptModifier2/Outputs";
    o.apiKey = [] { return GeminiClient::instance().getApiKey(); };
    o.historyQueue = &GenerationQueue::instance();
    return o;
}
} // namespace

} // namespace Services
