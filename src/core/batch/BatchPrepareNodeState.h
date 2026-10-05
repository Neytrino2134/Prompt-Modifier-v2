#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <QRectF>
#include <QJsonObject>
#include <QJsonArray>
#include <vector>

namespace Canvas {
class NodeEntity;
}

namespace Core::Batch {

struct BatchPrepareViews {
    QString front;
    QString back;
    QString left;
    QString right;

    QString getView(const QString& key) const {
        if (key == "front") return front;
        if (key == "back") return back;
        if (key == "left") return left;
        if (key == "right") return right;
        return QString();
    }

    void setView(const QString& key, const QString& path) {
        if (key == "front") front = path;
        else if (key == "back") back = path;
        else if (key == "left") left = path;
        else if (key == "right") right = path;
    }

    QJsonObject toJson() const {
        QJsonObject o;
        o["front"] = front.isEmpty() ? QJsonValue(QJsonValue::Null) : front;
        o["back"] = back.isEmpty() ? QJsonValue(QJsonValue::Null) : back;
        o["left"] = left.isEmpty() ? QJsonValue(QJsonValue::Null) : left;
        o["right"] = right.isEmpty() ? QJsonValue(QJsonValue::Null) : right;
        return o;
    }

    static BatchPrepareViews fromJson(const QJsonObject& o) {
        BatchPrepareViews v;
        v.front = o["front"].isString() ? o["front"].toString() : "";
        v.back = o["back"].isString() ? o["back"].toString() : "";
        v.left = o["left"].isString() ? o["left"].toString() : "";
        v.right = o["right"].isString() ? o["right"].toString() : "";
        return v;
    }
};

struct BatchPrepareMutedViews {
    bool front{false};
    bool back{false};
    bool left{false};
    bool right{false};

    bool isMuted(const QString& key) const {
        if (key == "front") return front;
        if (key == "back") return back;
        if (key == "left") return left;
        if (key == "right") return right;
        return false;
    }

    void setMuted(const QString& key, bool muted) {
        if (key == "front") front = muted;
        else if (key == "back") back = muted;
        else if (key == "left") left = muted;
        else if (key == "right") right = muted;
    }

    void toggleMuted(const QString& key) {
        setMuted(key, !isMuted(key));
    }

    QJsonObject toJson() const {
        QJsonObject o;
        o["front"] = front;
        o["back"] = back;
        o["left"] = left;
        o["right"] = right;
        return o;
    }

    static BatchPrepareMutedViews fromJson(const QJsonObject& o) {
        BatchPrepareMutedViews m;
        m.front = o["front"].toBool(false);
        m.back = o["back"].toBool(false);
        m.left = o["left"].toBool(false);
        m.right = o["right"].toBool(false);
        return m;
    }
};

struct BatchPreparePack {
    QString id;
    QString name;
    qint64 createdAt{0};
    bool enabled{true};
    BatchPrepareViews views;
    BatchPrepareMutedViews mutedViews;
    QString taskId;
    QString status{"queued"}; // queued, uploading, running, success, failed, cancelled
    int progress{0};
    QString modelUrl;
    QString thumbnailUrl;
    QString renderedImageUrl;
    QString error;

    QJsonObject toJson() const;
    static BatchPreparePack fromJson(const QJsonObject& o);
};

struct BatchPrepareGridConfig {
    QString preset{"2x2"};
    int cols{2};
    int rows{2};
    int borderWidth{20};
    QString borderMode{"inner"};
    bool enableBorder{true};
    QRectF bounds{0.0, 0.0, 1.0, 1.0};
    QVector<float> colDividers;
    QVector<float> rowDividers;
    bool customDividers{true};

    void applyPreset(const QString& p);
    QJsonObject toJson() const;
    static BatchPrepareGridConfig fromJson(const QJsonObject& o);
};

struct BatchPrepareNodeState {
    QStringList inputImages;
    int selectedInputIndex{0};
    QString assetBaseName{"Asset_Name"};
    BatchPrepareGridConfig gridConfig;
    QStringList slicedImages;
    int selectedSliceIndex{-1};
    BatchPrepareViews activeViews;
    BatchPrepareMutedViews mutedViews;
    bool autoSendToViews{true};
    QString activePackId;
    std::vector<BatchPreparePack> packs;
    bool isBatchRunning{false};
    int batchProgressCompleted{0};
    int batchProgressTotal{0};
    int batchProgressPercent{0};

    QJsonObject toJson() const;
    static BatchPrepareNodeState fromJson(const QJsonObject& o);

    void saveToNode(Canvas::NodeEntity& node) const;
    static BatchPrepareNodeState fromNode(const Canvas::NodeEntity& node);

    // Pack operations
    void addPackFromActiveViews(const QString& name = "");
    void duplicatePack(const QString& packId);
    void deletePack(const QString& packId);
    void setPackEnabled(const QString& packId, bool enabled);
    void selectPack(const QString& packId);
    void setAllPacksEnabled(bool enabled);
    void invertPacksSelection();

    // Slicing
    std::vector<QRectF> computeSliceRects(int imageWidth, int imageHeight) const;
    QStringList sliceImage(const QString& sourceImagePath, const QString& outputDir) const;
};

} // namespace Core::Batch
