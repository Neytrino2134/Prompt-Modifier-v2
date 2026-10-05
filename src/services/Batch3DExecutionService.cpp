#include "Batch3DExecutionService.h"
#include "TripoClient.h"
#include <QFile>
#include <QSaveFile>
#include <QBuffer>
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDataStream>
#include <limits>
#include <array>

namespace Services {

Batch3DExecutionService& Batch3DExecutionService::instance() {
    static Batch3DExecutionService service;
    return service;
}

bool Batch3DExecutionService::startBatch(
    const Core::Batch::BatchPrepareNodeState& state,
    ProgressCallback onProgress,
    PackFinishedCallback onPackFinished,
    BatchFinishedCallback onBatchFinished,
    QString* error
) {
    if (m_isRunning) {
        if (error) *error = "A 3D batch is already in progress";
        return false;
    }

    m_pendingPacks.clear();
    for (const auto& p : state.packs) {
        if (p.enabled) {
            // Check if it has at least one view
            if (!p.views.front.isEmpty() || !p.views.left.isEmpty() ||
                !p.views.back.isEmpty() || !p.views.right.isEmpty()) {
                m_pendingPacks.push_back(p);
            }
        }
    }

    if (m_pendingPacks.empty()) {
        if (error) *error = "No enabled packs with view images selected for batch generation";
        return false;
    }

    m_isRunning = true;
    m_totalCount = static_cast<int>(m_pendingPacks.size());
    m_completedCount = 0;
    m_failedCount = 0;
    m_activeTasks.clear();

    m_onProgress = std::move(onProgress);
    m_onPackFinished = std::move(onPackFinished);
    m_onBatchFinished = std::move(onBatchFinished);

    processNextQueue();
    return true;
}

void Batch3DExecutionService::cancelBatch() {
    if (!m_isRunning) return;

    for (auto it = m_activeTasks.begin(); it != m_activeTasks.end(); ++it) {
        TripoClient::instance().cancelTask(it.value());
    }
    m_activeTasks.clear();
    m_pendingPacks.clear();
    m_isRunning = false;

    if (m_onBatchFinished) {
        m_onBatchFinished(m_completedCount, m_failedCount);
    }
    emit batchCompleted(m_completedCount, m_failedCount);
}

void Batch3DExecutionService::processNextQueue() {
    if (!m_isRunning) return;

    // Concurrency limit: 2 active generation tasks
    while (m_activeTasks.size() < 2 && !m_pendingPacks.empty()) {
        auto pack = m_pendingPacks.back();
        m_pendingPacks.pop_back();

        TripoGenerateRequest req;
        req.frontImagePath = pack.mutedViews.front ? "" : pack.views.front;
        req.leftImagePath = pack.mutedViews.left ? "" : pack.views.left;
        req.backImagePath = pack.mutedViews.back ? "" : pack.views.back;
        req.rightImagePath = pack.mutedViews.right ? "" : pack.views.right;

        // If all 4 are present, multiview; otherwise image_to_3d with first non-empty
        if (!req.frontImagePath.isEmpty() && !req.leftImagePath.isEmpty() &&
            !req.backImagePath.isEmpty() && !req.rightImagePath.isEmpty()) {
            req.mode = "multiview_to_3d";
        } else {
            req.mode = "image_to_3d";
            if (req.frontImagePath.isEmpty()) {
                if (!req.leftImagePath.isEmpty()) req.frontImagePath = req.leftImagePath;
                else if (!req.backImagePath.isEmpty()) req.frontImagePath = req.backImagePath;
                else if (!req.rightImagePath.isEmpty()) req.frontImagePath = req.rightImagePath;
            }
        }

        const QString packId = pack.id;

        auto progressCb = [this, packId](int percent, const QString& /*statusMsg*/) {
            if (m_onProgress) m_onProgress(packId, percent);
        };

        auto resultCb = [this, packId](bool ok, const TripoTaskResult& r) {
            m_activeTasks.remove(packId);

            if (ok && r.status == "success") {
                m_completedCount++;
                if (m_onPackFinished) {
                    m_onPackFinished(packId, true, r.output.modelUrl, r.output.renderedImageUrl, "");
                }
            } else {
                m_failedCount++;
                if (m_onPackFinished) {
                    m_onPackFinished(packId, false, "", "", r.errorMessage.isEmpty() ? "Generation failed" : r.errorMessage);
                }
            }

            const int done = m_completedCount + m_failedCount;
            const int pct = m_totalCount > 0 ? (done * 100) / m_totalCount : 100;
            emit batchProgressChanged(done, m_totalCount, pct);

            if (m_pendingPacks.empty() && m_activeTasks.empty()) {
                m_isRunning = false;
                if (m_onBatchFinished) {
                    m_onBatchFinished(m_completedCount, m_failedCount);
                }
                emit batchCompleted(m_completedCount, m_failedCount);
            } else {
                processNextQueue();
            }
        };

        QString taskId = TripoClient::instance().startGeneration(req, progressCb, resultCb);
        if (!taskId.isEmpty()) {
            m_activeTasks.insert(packId, taskId);
        } else {
            // Immediate dispatch failure
            m_failedCount++;
            if (m_onPackFinished) {
                m_onPackFinished(packId, false, "", "", "Could not submit task to Tripo");
            }
        }
    }
}

bool Batch3DExecutionService::exportBatchPacksZip(
    const std::vector<Core::Batch::BatchPreparePack>& packs,
    const QString& assetBaseName,
    const QString& destinationZipPath,
    QString* error
) {
    if (packs.empty()) {
        if (error) *error = "No packs available to export";
        return false;
    }

    QSaveFile file(destinationZipPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }

    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);

    struct ZipEntry {
        QByteArray name;
        quint32 offset{0};
        quint32 crc{0};
        quint32 size{0};
    };
    QVector<ZipEntry> entries;
    QJsonArray manifestPacks;

    auto appendFile = [&](const QByteArray& entryName, QIODevice& source) -> bool {
        if (file.pos() > std::numeric_limits<quint32>::max()) return false;
        ZipEntry e{entryName, static_cast<quint32>(file.pos()), 0, 0};

        stream << static_cast<quint32>(0x04034b50)
               << static_cast<quint16>(20)
               << static_cast<quint16>(0x808)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0x21)
               << static_cast<quint32>(0)
               << static_cast<quint32>(0)
               << static_cast<quint32>(0)
               << static_cast<quint16>(entryName.size())
               << static_cast<quint16>(0);
        file.write(entryName);

        static const auto crcTable = [] {
            std::array<quint32, 256> table{};
            for (quint32 i = 0; i < 256; ++i) {
                auto val = i;
                for (int b = 0; b < 8; ++b) val = (val >> 1) ^ ((val & 1) ? 0xedb88320u : 0u);
                table[i] = val;
            }
            return table;
        }();

        quint32 crc = 0xffffffff;
        quint64 size = 0;
        while (!source.atEnd()) {
            const auto chunk = source.read(64 * 1024);
            if (chunk.isEmpty()) return false;
            size += chunk.size();
            if (size > std::numeric_limits<quint32>::max() || file.pos() + chunk.size() > std::numeric_limits<quint32>::max()) return false;
            for (unsigned char b : chunk) crc = (crc >> 8) ^ crcTable[(crc ^ b) & 0xff];
            if (file.write(chunk) != chunk.size()) return false;
        }
        e.crc = crc ^ 0xffffffff;
        e.size = static_cast<quint32>(size);
        stream << static_cast<quint32>(0x08074b50) << e.crc << e.size << e.size;
        entries.push_back(e);
        return stream.status() == QDataStream::Ok;
    };

    for (size_t i = 0; i < packs.size(); ++i) {
        const auto& pack = packs[i];
        QString folder = QString("%1_%2").arg(assetBaseName.isEmpty() ? "Asset" : assetBaseName)
                                         .arg(i + 1, 2, 10, QChar('0'));

        const struct { QString slot; QString path; } views[4] = {
            {"front", pack.views.front},
            {"left", pack.views.left},
            {"back", pack.views.back},
            {"right", pack.views.right}
        };

        QJsonObject packObj = pack.toJson();
        packObj["folder"] = folder;
        manifestPacks.append(packObj);

        for (const auto& v : views) {
            if (v.path.isEmpty() || !QFile::exists(v.path)) continue;
            QFile srcFile(v.path);
            if (srcFile.open(QIODevice::ReadOnly)) {
                QString entryName = QString("%1/%2.%3").arg(folder).arg(v.slot).arg(QFileInfo(v.path).suffix().toLower());
                appendFile(entryName.toUtf8(), srcFile);
            }
        }
    }

    QByteArray manifestBytes = QJsonDocument(QJsonObject{
        {"format", "PromptModifier2.BatchPrepare"},
        {"version", 1},
        {"assetBaseName", assetBaseName},
        {"packs", manifestPacks}
    }).toJson(QJsonDocument::Indented);

    QBuffer manifestBuf(&manifestBytes);
    manifestBuf.open(QIODevice::ReadOnly);
    appendFile("manifest.json", manifestBuf);

    const auto centralStart = file.pos();
    for (const auto& e : entries) {
        stream << static_cast<quint32>(0x02014b50)
               << static_cast<quint16>(20)
               << static_cast<quint16>(20)
               << static_cast<quint16>(0x808)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0x21)
               << e.crc << e.size << e.size
               << static_cast<quint16>(e.name.size())
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint16>(0)
               << static_cast<quint32>(0)
               << e.offset;
        file.write(e.name);
    }

    const auto centralSize = file.pos() - centralStart;
    stream << static_cast<quint32>(0x06054b50)
           << static_cast<quint16>(0)
           << static_cast<quint16>(0)
           << static_cast<quint16>(entries.size())
           << static_cast<quint16>(entries.size())
           << static_cast<quint32>(centralSize)
           << static_cast<quint32>(centralStart)
           << static_cast<quint16>(0);

    if (stream.status() != QDataStream::Ok || !file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace Services
