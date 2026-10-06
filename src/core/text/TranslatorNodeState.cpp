#include "TextNodeStatesSupport.h"

namespace Core {
namespace Text {

const std::vector<TranslatorLanguage> &TranslatorNodeState::getSupportedLanguages() {
    return s_supportedLanguages;
}

const TranslatorLanguage *TranslatorNodeState::findLanguage(const std::string &code) {
    for (const auto &lang : s_supportedLanguages) {
        if (lang.code == code)
            return &lang;
    }
    return nullptr;
}

std::string TranslatorNodeState::getNextLanguageCode(const std::string &currentCode) {
    for (size_t i = 0; i < s_supportedLanguages.size(); ++i) {
        if (s_supportedLanguages[i].code == currentCode) {
            size_t nextIdx = (i + 1) % s_supportedLanguages.size();
            return s_supportedLanguages[nextIdx].code;
        }
    }
    return "ru";
}

QJsonObject TranslatorNodeState::toJson() const {
    QJsonObject obj;
    obj["inputText"] = QString::fromStdString(inputText);
    obj["targetLanguage"] = QString::fromStdString(targetLanguage);
    obj["translatedText"] = QString::fromStdString(translatedText);
    obj["model"] = QString::fromStdString(model);
    if (!image.empty()) {
        obj["image"] = QString::fromStdString(image);
    }
    return obj;
}

TranslatorNodeState TranslatorNodeState::fromJson(const QJsonObject &obj) {
    TranslatorNodeState state;
    if (obj.contains("inputText")) {
        state.inputText = obj["inputText"].toString().toStdString();
    }
    if (obj.contains("targetLanguage")) {
        state.targetLanguage = obj["targetLanguage"].toString().toStdString();
    }
    if (obj.contains("translatedText")) {
        state.translatedText = obj["translatedText"].toString().toStdString();
    }
    if (obj.contains("model")) {
        QString m = obj["model"].toString();
        state.model = m.contains("pro", Qt::CaseInsensitive) ? "pro" : "flash";
    }
    if (obj.contains("image") && !obj["image"].isNull()) {
        state.image = obj["image"].toString().toStdString();
    }
    return state;
}

std::string TranslatorNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

TranslatorNodeState TranslatorNodeState::fromJsonString(const std::string &jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    TranslatorNodeState fallback;
    fallback.inputText = jsonStr;
    return fallback;
}

TranslatorNodeState TranslatorNodeState::fromNode(const Canvas::NodeEntity &node) {
    std::string origJson = node.getProperty("react_original_node", "");
    if (!origJson.empty()) {
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(origJson), &err);
        if (err.error == QJsonParseError::NoError && doc.isObject()) {
            QJsonObject obj = doc.object();
            if (obj.contains("value") && obj["value"].isString()) {
                return fromJsonString(obj["value"].toString().toStdString());
            } else if (obj.contains("inputText") || obj.contains("targetLanguage")) {
                return fromJson(obj);
            }
        }
    }

    std::string stateJson = node.getProperty("translator_state", "");
    if (!stateJson.empty()) {
        return fromJsonString(stateJson);
    }

    TranslatorNodeState state;
    state.inputText = node.getProperty("input_text", node.getContentText());
    state.targetLanguage = node.getProperty("target_language", "ru");
    state.translatedText = node.getProperty("translated_text", "");
    state.model = node.getProperty("model", "flash");
    return state;
}

void TranslatorNodeState::saveToNode(Canvas::NodeEntity &node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("translator_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setProperty("input_text", inputText);
    node.setProperty("target_language", targetLanguage);
    node.setProperty("translated_text", translatedText);
    node.setProperty("model", model);

    node.setContentText(inputText);
    node.markDirty();
}

} // namespace Text
} // namespace Core
