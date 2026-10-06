#include "TextNodeStatesSupport.h"

namespace Core {
namespace Text {

QJsonObject PromptSanitizerNodeState::toJson() const {
    QJsonObject obj;
    obj["sanitizedPrompt"] = QString::fromStdString(sanitizedPrompt);
    return obj;
}

PromptSanitizerNodeState PromptSanitizerNodeState::fromJson(const QJsonObject& obj) {
    PromptSanitizerNodeState state;
    if (obj.contains("sanitizedPrompt")) {
        state.sanitizedPrompt = obj["sanitizedPrompt"].toString().toStdString();
    } else if (obj.contains("value")) {
        state.sanitizedPrompt = obj["value"].toString().toStdString();
    }
    return state;
}

std::string PromptSanitizerNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

PromptSanitizerNodeState PromptSanitizerNodeState::fromJsonString(const std::string& jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    PromptSanitizerNodeState fallback;
    fallback.sanitizedPrompt = jsonStr;
    return fallback;
}

PromptSanitizerNodeState PromptSanitizerNodeState::fromNode(const Canvas::NodeEntity& node) {
    std::string stateJson = node.getProperty("prompt_sanitizer_state", "");
    if (!stateJson.empty()) {
        return fromJsonString(stateJson);
    }
    std::string origJson = node.getProperty("react_original_node", "");
    if (!origJson.empty()) {
        return fromJsonString(origJson);
    }
    PromptSanitizerNodeState state;
    state.sanitizedPrompt = node.getContentText();
    return state;
}

void PromptSanitizerNodeState::saveToNode(Canvas::NodeEntity& node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("prompt_sanitizer_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setContentText(sanitizedPrompt);
    node.markDirty();
}

} // namespace Text
} // namespace Core
