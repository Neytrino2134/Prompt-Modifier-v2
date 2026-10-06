#include "TextNodeStatesSupport.h"

namespace Core {
namespace Text {

QJsonObject ImageAnalyzerNodeState::toJson() const {
    QJsonObject obj;
    obj["image"] = QString::fromStdString(imagePath);
    obj["description"] = QString::fromStdString(description);
    obj["softPrompt"] = softPrompt;
    return obj;
}

ImageAnalyzerNodeState ImageAnalyzerNodeState::fromJson(const QJsonObject &obj) {
    ImageAnalyzerNodeState state;
    if (obj.contains("image") && obj["image"].isString())
        state.imagePath = obj["image"].toString().toStdString();
    if (obj.contains("image_path") && obj["image_path"].isString())
        state.imagePath = obj["image_path"].toString().toStdString();
    if (obj.contains("description"))
        state.description = obj["description"].toString().toStdString();
    if (obj.contains("softPrompt"))
        state.softPrompt = obj["softPrompt"].toBool(false);
    return state;
}

std::string ImageAnalyzerNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

ImageAnalyzerNodeState ImageAnalyzerNodeState::fromJsonString(const std::string &jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    ImageAnalyzerNodeState fallback;
    fallback.description = jsonStr;
    return fallback;
}

ImageAnalyzerNodeState ImageAnalyzerNodeState::fromNode(const Canvas::NodeEntity &node) {
    std::string stateJson = node.getProperty("image_analyzer_state", "");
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
            } else if (obj.contains("image") || obj.contains("description")) {
                return fromJson(obj);
            }
        }
    }
    ImageAnalyzerNodeState state;
    state.imagePath = node.getProperty("image_path", node.getImagePathA());
    state.description = node.getContentText();
    state.softPrompt = (node.getProperty("soft_prompt", "false") == "true");
    return state;
}

void ImageAnalyzerNodeState::saveToNode(Canvas::NodeEntity &node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("image_analyzer_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setProperty("image_path", imagePath);
    node.setImagePathA(imagePath);
    node.setProperty("description", description);
    node.setProperty("soft_prompt", softPrompt ? "true" : "false");
    node.setContentText(description);
    node.markDirty();
}

} // namespace Text
} // namespace Core
