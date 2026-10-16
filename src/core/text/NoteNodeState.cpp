#include "TextNodeStatesSupport.h"

namespace Core {
namespace Text {

QJsonObject NoteNodeState::toJson() const {
    QJsonObject obj;
    obj["text"] = QString::fromStdString(text);
    obj["activeTab"] = QString::fromStdString(activeTab);
    obj["isMinimal"] = isMinimal;

    QJsonObject styleObj;
    styleObj["fontSize"] = style.fontSize;
    styleObj["color"] = QString::fromStdString(style.color);
    styleObj["isBold"] = style.isBold;
    styleObj["isItalic"] = style.isItalic;
    styleObj["textAlign"] = QString::fromStdString(style.textAlign);
    obj["style"] = styleObj;

    QJsonArray refsArr;
    for (const auto &ref : references) {
        QJsonObject r;
        r["id"] = QString::fromStdString(ref.id);
        r["image"] = QString::fromStdString(ref.image);
        r["caption"] = QString::fromStdString(ref.caption);
        refsArr.append(r);
    }
    obj["references"] = refsArr;

    return obj;
}

NoteNodeState NoteNodeState::fromJson(const QJsonObject &obj) {
    NoteNodeState state;
    if (obj.contains("text"))
        state.text = obj["text"].toString().toStdString();
    if (obj.contains("activeTab"))
        state.activeTab = obj["activeTab"].toString("note").toStdString();
    if (obj.contains("isMinimal"))
        state.isMinimal = obj["isMinimal"].toBool(false);

    if (obj.contains("style") && obj["style"].isObject()) {
        QJsonObject s = obj["style"].toObject();
        if (s.contains("fontSize"))
            state.style.fontSize = s["fontSize"].toInt(14);
        if (s.contains("color"))
            state.style.color = s["color"].toString("#ffffff").toStdString();
        if (s.contains("isBold"))
            state.style.isBold = s["isBold"].toBool(false);
        if (s.contains("isItalic"))
            state.style.isItalic = s["isItalic"].toBool(false);
        if (s.contains("textAlign"))
            state.style.textAlign = s["textAlign"].toString("left").toStdString();
    }

    if (obj.contains("references") && obj["references"].isArray()) {
        for (const auto &val : obj["references"].toArray()) {
            QJsonObject r = val.toObject();
            NoteReferenceItem item;
            item.id = r["id"].toString().toStdString();
            if(item.id.empty())item.id="reference-"+std::to_string(state.references.size());
            item.image = r["image"].toString().toStdString();
            item.caption = r["caption"].toString().toStdString();
            state.references.push_back(item);
        }
    }
    return state;
}

std::string NoteNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

NoteNodeState NoteNodeState::fromJsonString(const std::string &jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    NoteNodeState fallback;
    fallback.text = jsonStr;
    return fallback;
}

NoteNodeState NoteNodeState::fromNode(const Canvas::NodeEntity &node) {
    std::string stateJson = node.getProperty("note_state", "");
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
            } else if (obj.contains("text") || obj.contains("references")) {
                return fromJson(obj);
            }
        }
    }
    NoteNodeState state;
    state.text = node.getContentText();
    return state;
}

void NoteNodeState::saveToNode(Canvas::NodeEntity &node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("note_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setProperty("active_tab", activeTab);
    node.setContentText(text);
    // Publish original files in the same order as the reference cards.
    std::vector<std::string> images;
    images.reserve(references.size());
    for(const auto& reference:references)if(!reference.image.empty())images.push_back(reference.image);
    node.setGeneratedSlicePaths(images);
    if(!node.findPort("out_images"))node.addOutputPort("out_images","Nested images",Canvas::PortDataType::Image);
    node.markDirty();
}

void NoteNodeState::shuffleReferences() {
    if (references.size() < 2)
        return;
    for (size_t i = references.size() - 1; i > 0; --i) {
        size_t j = static_cast<size_t>(rand()) % (i + 1);
        std::swap(references[i], references[j]);
    }
}

} // namespace Text
} // namespace Core
