#include "BatchPrepareNodeState.h"
#include "canvas/NodeEntity.h"
#include <QJsonDocument>
#include <QDateTime>
#include <QUuid>
#include <QFileInfo>
#include <QDir>
#include <QImage>
#include <algorithm>
#include <cmath>

namespace Core::Batch {

QJsonObject BatchPreparePack::toJson() const {
    QJsonObject o;
    o["id"] = id;
    o["name"] = name;
    o["createdAt"] = createdAt;
    o["enabled"] = enabled;
    o["views"] = views.toJson();
    o["mutedViews"] = mutedViews.toJson();
    o["taskId"] = taskId;
    o["status"] = status;
    o["progress"] = progress;
    o["modelUrl"] = modelUrl;
    o["thumbnailUrl"] = thumbnailUrl;
    o["renderedImageUrl"] = renderedImageUrl;
    o["error"] = error;
    return o;
}

BatchPreparePack BatchPreparePack::fromJson(const QJsonObject& o) {
    BatchPreparePack p;
    p.id = o["id"].toString();
    p.name = o["name"].toString();
    p.createdAt = o["createdAt"].toVariant().toLongLong();
    p.enabled = o["enabled"].toBool(true);
    p.views = BatchPrepareViews::fromJson(o["views"].toObject());
    p.mutedViews = BatchPrepareMutedViews::fromJson(o["mutedViews"].toObject());
    p.taskId = o["taskId"].toString();
    p.status = o["status"].toString("queued");
    p.progress = o["progress"].toInt(0);
    p.modelUrl = o["modelUrl"].toString();
    p.thumbnailUrl = o["thumbnailUrl"].toString();
    p.renderedImageUrl = o["renderedImageUrl"].toString();
    p.error = o["error"].toString();
    return p;
}

void BatchPrepareGridConfig::applyPreset(const QString& p) {
    preset = p;
    if (p == "1x2") { cols = 2; rows = 1; }
    else if (p == "1x3") { cols = 3; rows = 1; }
    else if (p == "1x4") { cols = 4; rows = 1; }
    else if (p == "2x1") { cols = 1; rows = 2; }
    else if (p == "2x2") { cols = 2; rows = 2; }
    else if (p == "3x1") { cols = 1; rows = 3; }
    else if (p == "4x1") { cols = 1; rows = 4; }
    else {
        auto parts = p.split('x');
        if (parts.size() == 2) {
            int a = parts[0].toInt();
            int b = parts[1].toInt();
            if (a > 0 && b > 0) {
                if (a == 1) { cols = b; rows = 1; }
                else if (b == 1) { cols = 1; rows = a; }
                else { cols = a; rows = b; }
            }
        }
    }
}

QJsonObject BatchPrepareGridConfig::toJson() const {
    QJsonObject o;
    o["preset"] = preset;
    o["cols"] = cols;
    o["rows"] = rows;
    o["borderWidth"] = borderWidth;
    o["borderMode"] = borderMode;
    o["enableBorder"] = enableBorder;
    o["customDividers"] = customDividers;

    QJsonObject b;
    b["x"] = bounds.x();
    b["y"] = bounds.y();
    b["width"] = bounds.width();
    b["height"] = bounds.height();
    o["bounds"] = b;

    QJsonArray cdiv;
    for (float v : colDividers) cdiv.append(static_cast<double>(v));
    o["colDividers"] = cdiv;

    QJsonArray rdiv;
    for (float v : rowDividers) rdiv.append(static_cast<double>(v));
    o["rowDividers"] = rdiv;

    return o;
}

BatchPrepareGridConfig BatchPrepareGridConfig::fromJson(const QJsonObject& o) {
    BatchPrepareGridConfig g;
    g.preset = o["preset"].toString("2x2");
    g.cols = o["cols"].toInt(2);
    g.rows = o["rows"].toInt(2);
    g.borderWidth = o["borderWidth"].toInt(20);
    g.borderMode = o["borderMode"].toString("inner");
    g.enableBorder = o["enableBorder"].toBool(true);
    g.customDividers = o["customDividers"].toBool(true);

    if (o.contains("bounds")) {
        QJsonObject b = o["bounds"].toObject();
        g.bounds = QRectF(b["x"].toDouble(0.0), b["y"].toDouble(0.0),
                          b["width"].toDouble(1.0), b["height"].toDouble(1.0));
    }

    if (o.contains("colDividers")) {
        for (const auto& val : o["colDividers"].toArray()) {
            g.colDividers.push_back(static_cast<float>(val.toDouble()));
        }
    }
    if (o.contains("rowDividers")) {
        for (const auto& val : o["rowDividers"].toArray()) {
            g.rowDividers.push_back(static_cast<float>(val.toDouble()));
        }
    }
    return g;
}

QJsonObject BatchPrepareNodeState::toJson() const {
    QJsonObject o;
    QJsonArray inImgs;
    for (const auto& path : inputImages) inImgs.append(path);
    o["inputImages"] = inImgs;
    o["selectedInputIndex"] = selectedInputIndex;
    o["assetBaseName"] = assetBaseName;
    o["gridConfig"] = gridConfig.toJson();

    QJsonArray slcImgs;
    for (const auto& path : slicedImages) slcImgs.append(path);
    o["slicedImages"] = slcImgs;
    o["selectedSliceIndex"] = selectedSliceIndex<0?QJsonValue(QJsonValue::Null):QJsonValue(selectedSliceIndex);

    o["activeViews"] = activeViews.toJson();
    o["mutedViews"] = mutedViews.toJson();
    o["autoSendToViews"] = autoSendToViews;
    o["activePackId"] = activePackId.isEmpty() ? QJsonValue(QJsonValue::Null) : activePackId;

    QJsonArray pks;
    for (const auto& pack : packs) pks.append(pack.toJson());
    o["packs"] = pks;

    o["isBatchRunning"] = isBatchRunning;
    QJsonObject bp;
    bp["completed"] = batchProgressCompleted;
    bp["total"] = batchProgressTotal;
    bp["percent"] = batchProgressPercent;
    o["batchProgress"] = bp;

    return o;
}

BatchPrepareNodeState BatchPrepareNodeState::fromJson(const QJsonObject& o) {
    BatchPrepareNodeState s;
    if (o.contains("inputImages")) {
        for (const auto& v : o["inputImages"].toArray()) s.inputImages.append(v.toString());
    }
    s.selectedInputIndex = o["selectedInputIndex"].toInt(0);
    s.assetBaseName = o["assetBaseName"].toString("Asset_Name");

    if (o.contains("gridConfig")) {
        s.gridConfig = BatchPrepareGridConfig::fromJson(o["gridConfig"].toObject());
    }

    if (o.contains("slicedImages")) {
        for (const auto& v : o["slicedImages"].toArray()) s.slicedImages.append(v.toString());
    }
    s.selectedSliceIndex = o["selectedSliceIndex"].toInt(-1);

    if (o.contains("activeViews")) {
        s.activeViews = BatchPrepareViews::fromJson(o["activeViews"].toObject());
    }
    if (o.contains("mutedViews")) {
        s.mutedViews = BatchPrepareMutedViews::fromJson(o["mutedViews"].toObject());
    }
    s.autoSendToViews = o["autoSendToViews"].toBool(true);
    s.activePackId = o["activePackId"].toString();

    if (o.contains("packs")) {
        for (const auto& v : o["packs"].toArray()) {
            s.packs.push_back(BatchPreparePack::fromJson(v.toObject()));
        }
    }

    s.isBatchRunning = o["isBatchRunning"].toBool(false);
    if (o.contains("batchProgress")) {
        QJsonObject bp = o["batchProgress"].toObject();
        s.batchProgressCompleted = bp["completed"].toInt(0);
        s.batchProgressTotal = bp["total"].toInt(0);
        s.batchProgressPercent = bp["percent"].toInt(0);
    }

    return s;
}

void BatchPrepareNodeState::saveToNode(Canvas::NodeEntity& node) const {
    QJsonObject root = toJson();
    QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    node.setContentText(bytes.toStdString());
    node.setProperty("batch_prepare_state", bytes.toStdString());
    node.setProperty("asset_base_name", assetBaseName.toStdString());
    node.setProperty("packs_count", std::to_string(packs.size()));
    node.setProperty("active_pack_id", activePackId.toStdString());
    node.setProperty("is_batch_running", isBatchRunning ? "true" : "false");
}

BatchPrepareNodeState BatchPrepareNodeState::fromNode(const Canvas::NodeEntity& node) {
    std::string val = node.getProperty("batch_prepare_state");
    if (val.empty()) {
        val = node.getContentText();
    }
    if (val.empty() || val[0] != '{') {
        BatchPrepareNodeState s;
        return s;
    }

    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromRawData(val.data(), static_cast<int>(val.size())));
    if (!doc.isObject()) {
        BatchPrepareNodeState s;
        return s;
    }
    return fromJson(doc.object());
}

void BatchPrepareNodeState::addPackFromActiveViews(const QString& name) {
    BatchPreparePack pack;
    pack.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    pack.createdAt = QDateTime::currentMSecsSinceEpoch();
    pack.enabled = true;
    pack.name = name.isEmpty()
        ? QString("%1_%2").arg(assetBaseName).arg(packs.size() + 1, 2, 10, QChar('0'))
        : name;
    pack.views = activeViews;
    pack.mutedViews = mutedViews;
    pack.status = "queued";
    pack.progress = 0;

    packs.push_back(pack);
    activePackId = pack.id;
}

void BatchPrepareNodeState::duplicatePack(const QString& packId) {
    auto it = std::find_if(packs.begin(), packs.end(), [&](const BatchPreparePack& p) {
        return p.id == packId;
    });
    if (it == packs.end()) return;

    BatchPreparePack copy = *it;
    copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    copy.createdAt = QDateTime::currentMSecsSinceEpoch();
    copy.name += " (Copy)";
    copy.taskId.clear();
    copy.status = "queued";
    copy.progress = 0;
    copy.modelUrl.clear();
    copy.renderedImageUrl.clear();
    copy.thumbnailUrl.clear();
    copy.error.clear();

    packs.push_back(copy);
    activePackId = copy.id;activeViews=copy.views;mutedViews=copy.mutedViews;
}

void BatchPrepareNodeState::deletePack(const QString& packId) {
    const QString stableId=packId;
    auto it = std::find_if(packs.begin(), packs.end(), [&](const BatchPreparePack& p) {
        return p.id == stableId;
    });
    if (it != packs.end()) {
        packs.erase(it);
    }
    if (activePackId == stableId) {
        activePackId = packs.empty() ? QString() : packs.back().id;
        activeViews=packs.empty()?BatchPrepareViews{}:packs.back().views;mutedViews=packs.empty()?BatchPrepareMutedViews{}:packs.back().mutedViews;
    }
}

void BatchPrepareNodeState::setPackEnabled(const QString& packId, bool enabled) {
    for (auto& pack : packs) {
        if (pack.id == packId) {
            pack.enabled = enabled;
            break;
        }
    }
}

void BatchPrepareNodeState::selectPack(const QString& packId) {
    for (const auto& pack : packs) {
        if (pack.id == packId) {
            activePackId = pack.id;
            activeViews = pack.views;
            mutedViews = pack.mutedViews;
            break;
        }
    }
}

void BatchPrepareNodeState::setAllPacksEnabled(bool enabled) {
    for (auto& pack : packs) {
        pack.enabled = enabled;
    }
}

void BatchPrepareNodeState::invertPacksSelection() {
    for (auto& pack : packs) {
        pack.enabled = !pack.enabled;
    }
}

std::vector<QRectF> BatchPrepareNodeState::computeSliceRects(int imageWidth, int imageHeight) const {
    std::vector<QRectF> rects;
    if (imageWidth <= 0 || imageHeight <= 0) return rects;

    const int c = std::clamp(gridConfig.cols,1,32);
    const int r = std::clamp(gridConfig.rows,1,32);

    // Apply bounding box
    QRectF bounds = gridConfig.bounds;
    if (bounds.width() <= 0.0 || bounds.height() <= 0.0) {
        bounds = QRectF(0.0, 0.0, 1.0, 1.0);
    }

    const double originX = bounds.x() * imageWidth;
    const double originY = bounds.y() * imageHeight;
    const double boundedW = bounds.width() * imageWidth;
    const double boundedH = bounds.height() * imageHeight;

    const double bw = (gridConfig.enableBorder && gridConfig.borderWidth > 0)
        ? static_cast<double>(gridConfig.borderWidth)
        : 0.0;

    auto divisions=[](int count,const QVector<float>& custom,bool enabled){
        QVector<double> result{0.0};
        if(enabled && custom.size()==count-1){for(float v:custom)if(std::isfinite(v) && v>result.back() && v<1.0)result.push_back(v);}
        if(result.size()!=count){result={0.0};for(int i=1;i<count;++i)result.push_back(double(i)/count);}
        result.push_back(1.0);return result;
    };
    const auto xs=divisions(c,gridConfig.colDividers,gridConfig.customDividers);
    const auto ys=divisions(r,gridConfig.rowDividers,gridConfig.customDividers);

    for (int row = 0; row < r; ++row) {
        for (int col = 0; col < c; ++col) {
            double rx = originX + xs[col] * boundedW;
            double ry = originY + ys[row] * boundedH;
            double rw = (xs[col+1]-xs[col])*boundedW;
            double rh = (ys[row+1]-ys[row])*boundedH;

            // Inset borders
            if (bw > 0.0) {
                if (gridConfig.borderMode == "inner") {
                    // Inner divider gutter
                    double halfBw = bw * 0.5;
                    if (col > 0) { rx += halfBw; rw -= halfBw; }
                    if (col < c - 1) { rw -= halfBw; }
                    if (row > 0) { ry += halfBw; rh -= halfBw; }
                    if (row < r - 1) { rh -= halfBw; }
                } else {
                    // Inset all sides
                    rx += bw;
                    ry += bw;
                    rw -= bw * 2.0;
                    rh -= bw * 2.0;
                }
            }

            rw = std::max(1.0, rw);
            rh = std::max(1.0, rh);
            rects.push_back(QRectF(rx, ry, rw, rh));
        }
    }
    return rects;
}

QStringList BatchPrepareNodeState::sliceImage(const QString& sourceImagePath, const QString& outputDir) const {
    QStringList resultPaths;
    QImage src(sourceImagePath);
    if (src.isNull()) return resultPaths;

    QDir outDir(QDir(outputDir).filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    if (!outDir.exists()) outDir.mkpath(".");

    auto rects = computeSliceRects(src.width(), src.height());
    QFileInfo fi(sourceImagePath);
    QString base = fi.completeBaseName();

    for (size_t i = 0; i < rects.size(); ++i) {
        QRect pixelRect = rects[i].toRect().intersected(QRect(0, 0, src.width(), src.height()));
        if (pixelRect.width() <= 0 || pixelRect.height() <= 0) continue;

        QImage cropped = src.copy(pixelRect);
        QString outFileName = QString("%1_slice_%2.png").arg(base).arg(i + 1, 2, 10, QChar('0'));
        QString outFilePath = outDir.filePath(outFileName);
        if (cropped.save(outFilePath, "PNG")) {
            resultPaths.append(outFilePath);
        }
    }
    return resultPaths;
}

} // namespace Core::Batch
