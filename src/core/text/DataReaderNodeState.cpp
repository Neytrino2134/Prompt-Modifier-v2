#include "TextNodeStatesSupport.h"

namespace Core {
namespace Text {

QJsonObject DataReaderNodeState::toJson() const {
    QJsonObject obj;
    obj["text"] = QString::fromStdString(text);
    QJsonArray imgsArr;
    for (const auto &img : images) {
        imgsArr.append(QString::fromStdString(img));
    }
    obj["images"] = imgsArr;
    QJsonArray media;for(const auto& path:mediaFiles)media.append(QString::fromStdString(path));obj["media"]=media;
    if (!mediaUrl.empty())
        obj["mediaUrl"] = QString::fromStdString(mediaUrl);
    obj["mediaType"] = QString::fromStdString(mediaType);
    obj["selectedImageIndex"] = selectedImageIndex;
    return obj;
}

DataReaderNodeState DataReaderNodeState::fromJson(const QJsonObject &obj) {
    DataReaderNodeState state;
    if (obj.contains("text"))
        state.text = obj["text"].toString().toStdString();
    if (obj.contains("images") && obj["images"].isArray()) {
        for (const auto &val : obj["images"].toArray()) {
            state.images.push_back(val.toString().toStdString());
        }
    } else if (obj.contains("image") && obj["image"].isString()) {
        state.images.push_back(obj["image"].toString().toStdString());
    }
    if (obj.contains("mediaUrl"))
        state.mediaUrl = obj["mediaUrl"].toString().toStdString();
    for(const auto& path:obj["media"].toArray())if(!path.toString().isEmpty())state.mediaFiles.push_back(path.toString().toStdString());
    if(state.mediaFiles.empty()&&!state.mediaUrl.empty())state.mediaFiles.push_back(state.mediaUrl);
    if (obj.contains("mediaType"))
        state.mediaType = obj["mediaType"].toString().toStdString();
    if (obj.contains("selectedImageIndex"))
        state.selectedImageIndex = obj["selectedImageIndex"].toInt(0);
    return state;
}

std::string DataReaderNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

DataReaderNodeState DataReaderNodeState::fromJsonString(const std::string &jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    DataReaderNodeState fallback;
    fallback.text = jsonStr;
    return fallback;
}

DataReaderNodeState DataReaderNodeState::fromNode(const Canvas::NodeEntity &node) {
    std::string stateJson = node.getProperty("data_reader_state", "");
    if (!stateJson.empty()) {
        return fromJsonString(stateJson);
    }
    std::string origJson = node.getProperty("react_original_node", "");
    if (!origJson.empty()) {
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(origJson), &err);
        if (err.error == QJsonParseError::NoError && doc.isObject()) {
            QJsonObject obj = doc.object();
            if (obj.contains("value") && obj["value"].isString()) {
                return fromJsonString(obj["value"].toString().toStdString());
            } else if (obj.contains("text") || obj.contains("images")) {
                return fromJson(obj);
            }
        }
    }
    DataReaderNodeState state;
    state.text = node.getContentText();
    return state;
}

void DataReaderNodeState::saveToNode(Canvas::NodeEntity &node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("data_reader_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setContentText(text);
    // Keep legacy image consumers/connection previews consistent with the typed
    // reader outputs. These are references to originals, never preview pixels.
    node.setImagePathA(images.empty()?std::string():images.front());
    node.setGeneratedSlicePaths(images);
    node.markDirty();
}

} // namespace Text
} // namespace Core
