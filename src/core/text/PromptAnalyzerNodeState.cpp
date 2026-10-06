#include "TextNodeStatesSupport.h"

namespace Core {
namespace Text {

QJsonObject PromptAnalyzerNodeState::toJson() const {
    QJsonObject obj;
    obj["environment"] = QString::fromStdString(environment);
    QJsonArray charsArr;
    for (const auto &ch : characters) {
        charsArr.append(QString::fromStdString(ch));
    }
    obj["characters"] = charsArr;
    obj["action"] = QString::fromStdString(action);
    obj["emotion"] = QString::fromStdString(emotion);
    obj["style"] = QString::fromStdString(style);
    obj["softPrompt"] = softPrompt;
    return obj;
}

PromptAnalyzerNodeState PromptAnalyzerNodeState::fromJson(const QJsonObject &obj) {
    PromptAnalyzerNodeState state;
    if (obj.contains("environment"))
        state.environment = obj["environment"].toString().toStdString();
    if (obj.contains("characters") && obj["characters"].isArray()) {
        for (const auto &val : obj["characters"].toArray()) {
            state.characters.push_back(val.toString().toStdString());
        }
    }
    if (obj.contains("action"))
        state.action = obj["action"].toString().toStdString();
    if (obj.contains("emotion"))
        state.emotion = obj["emotion"].toString().toStdString();
    if (obj.contains("style"))
        state.style = obj["style"].toString().toStdString();
    if (obj.contains("softPrompt"))
        state.softPrompt = obj["softPrompt"].toBool(false);
    return state;
}

std::string PromptAnalyzerNodeState::getCombinedPrompt() const {
    std::vector<std::string> parts;
    if (!characters.empty()) {
        std::string charList;
        for (size_t i = 0; i < characters.size(); ++i) {
            if (i > 0)
                charList += ", ";
            charList += characters[i];
        }
        parts.push_back(charList);
    }
    if (!action.empty())
        parts.push_back(action);
    if (!environment.empty())
        parts.push_back(environment);
    if (!emotion.empty())
        parts.push_back(emotion);
    if (!style.empty())
        parts.push_back(style);

    std::string combined;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0)
            combined += ", ";
        combined += parts[i];
    }
    return combined;
}

std::string PromptAnalyzerNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

PromptAnalyzerNodeState PromptAnalyzerNodeState::fromJsonString(const std::string &jsonStr) {
    QString qstr = QString::fromStdString(jsonStr).trimmed();
    if (qstr.startsWith("```json")) {
        qstr.remove(0, 7);
        if (qstr.endsWith("```"))
            qstr.chop(3);
        qstr = qstr.trimmed();
    } else if (qstr.startsWith("```")) {
        qstr.remove(0, 3);
        if (qstr.endsWith("```"))
            qstr.chop(3);
        qstr = qstr.trimmed();
    }
    int firstBrace = qstr.indexOf('{');
    int lastBrace = qstr.lastIndexOf('}');
    if (firstBrace != -1 && lastBrace > firstBrace) {
        qstr = qstr.mid(firstBrace, lastBrace - firstBrace + 1);
    }

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(qstr.toUtf8(), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    PromptAnalyzerNodeState fallback;
    fallback.environment = jsonStr;
    return fallback;
}

PromptAnalyzerNodeState PromptAnalyzerNodeState::fromNode(const Canvas::NodeEntity &node) {
    std::string stateJson = node.getProperty("prompt_analyzer_state", "");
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
            } else if (obj.contains("environment") || obj.contains("characters")) {
                return fromJson(obj);
            }
        }
    }

    PromptAnalyzerNodeState state;
    state.environment = node.getProperty("environment", "");
    std::string charProp = node.getProperty("characters", "");
    if (!charProp.empty())
        state.characters.push_back(charProp);
    state.action = node.getProperty("action", "");
    state.emotion = node.getProperty("emotion", "");
    state.style = node.getProperty("style", "");
    state.softPrompt = (node.getProperty("soft_prompt", "false") == "true");
    return state;
}

void PromptAnalyzerNodeState::saveToNode(Canvas::NodeEntity &node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("prompt_analyzer_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setProperty("environment", environment);
    node.setProperty("characters", characters.empty() ? "" : characters[0]);
    node.setProperty("action", action);
    node.setProperty("emotion", emotion);
    node.setProperty("style", style);
    node.setProperty("soft_prompt", softPrompt ? "true" : "false");
    std::string comb = getCombinedPrompt();
    node.setContentText(comb.empty() ? environment : comb);
    node.markDirty();
}

} // namespace Text
} // namespace Core
