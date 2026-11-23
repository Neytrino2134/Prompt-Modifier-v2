#include "BatchImageServiceSupport.h"

namespace Services {

bool BatchImageService::persist() {
    if (m_invalidJournal) {
        const auto backup = m_path + ".corrupt-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!QFile::copy(m_path, backup)) {
            emit storageError("Cannot preserve damaged Batch journal; new state was not written.");
            return false;
        }
        m_invalidJournal = false;
    }
    QJsonArray jobs;
    for (const auto &j : m_jobs) {
        QJsonArray items;
        for (const auto &i : j.items)
            items.append(QJsonObject{{"key", i.key},
                                     {"frame", i.frame},
                                     {"prompt", i.request.prompt},
                                     {"model", i.request.model},
                                     {"aspectRatio", i.request.aspectRatio},
                                     {"resolution", i.request.resolution},
                                     {"crop169", i.request.crop169},
                                     {"autoSave", i.request.autoSave},
                                     {"output", i.output},
                                     {"error", i.error}});
        jobs.append(QJsonObject{{"id", j.id},
                                {"remoteName", j.remoteName},
                                {"title", j.title},
                                {"deviceId", j.deviceId}, {"deviceName", j.deviceName},
                                {"remoteOnly", j.remoteOnly},
                                {"accountFingerprint", j.accountFingerprint},
                                {"state", j.state},
                                {"error", j.error},
                                {"created", j.created.toString(Qt::ISODateWithMs)},
                                {"items", items},
                                {"document", j.document},
                                {"nodeId", QString::number(j.nodeId)},
                                {"originToken", j.originToken},
                                {"resultFile", j.resultFile},
                                {"cancelRequested", j.cancelRequested},
                                {"cancelAcknowledged", j.cancelAcknowledged},
                                {"failures", j.failures},
                                {"nextAttempt", j.nextAttempt.toString(Qt::ISODateWithMs)}});
    }
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile f(m_path);
    const auto bytes =
        QJsonDocument(QJsonObject{{"version", 1}, {"jobs", jobs}}).toJson(QJsonDocument::Compact);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        emit storageError("Cannot save Batch journal: " + f.errorString());
        return false;
    }
    return true;
}

void BatchImageService::load() {
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return;
    QJsonParseError parse;
    const auto root = QJsonDocument::fromJson(file.readAll(), &parse).object();
    if (parse.error != QJsonParseError::NoError || root["version"].toInt() != 1 || !root["jobs"].isArray()) {
        m_invalidJournal = true;
        QTimer::singleShot(0, this, [this] {
            emit storageError("Invalid Batch journal; original file will be preserved in a backup.");
        });
        return;
    }
    QSet<QString> ids;
    for (const auto &v : root["jobs"].toArray()) {
        const auto o = v.toObject();
        BatchImageJob j;
        j.id = o["id"].toString();
        j.remoteName = o["remoteName"].toString();
        j.title = o["title"].toString();
        j.deviceId = o["deviceId"].toString();
        j.deviceName = o["deviceName"].toString();
        j.remoteOnly = o["remoteOnly"].toBool();
        j.accountFingerprint = o["accountFingerprint"].toString();
        j.state = canonical(o["state"].toString());
        j.error = o["error"].toString();
        j.created = QDateTime::fromString(o["created"].toString(), Qt::ISODateWithMs);
        j.document = o["document"].toString();
        j.nodeId = o["nodeId"].toString().toULongLong();
        j.originToken = o["originToken"].toString();
        j.resultFile = o["resultFile"].toString();
        j.cancelRequested = o["cancelRequested"].toBool();
        j.cancelAcknowledged = o["cancelAcknowledged"].toBool();
        j.failures = std::clamp(o["failures"].toInt(), 0, 6);
        j.nextAttempt = QDateTime::fromString(o["nextAttempt"].toString(), Qt::ISODateWithMs);
        if (!terminal(j.state) && !resource(j.remoteName, "batches")) {
            j.state = "Interrupted";
            j.error = "Submission acknowledgement was not saved or is invalid; generation is not "
                      "automatically repeated.";
        }
        for (const auto &p : o["items"].toArray()) {
            const auto a = p.toObject();
            BatchImageItem i;
            i.key = a["key"].toString();
            i.frame = a["frame"].toInt();
            i.request.prompt = a["prompt"].toString();
            i.request.model = a["model"].toString();
            i.request.frame = i.frame;
            i.request.aspectRatio = a["aspectRatio"].toString("Auto");
            i.request.resolution = a["resolution"].toString("1K");
            i.request.crop169 = a["crop169"].toBool();
            i.request.autoSave = a["autoSave"].toBool();
            i.output = a["output"].toString();
            i.error = a["error"].toString();
            j.items.push_back(i);
        }
        if (!j.id.isEmpty() && !ids.contains(j.id)) {
            ids.insert(j.id);
            m_jobs.push_back(j);
        }
    }
}

} // namespace Services
