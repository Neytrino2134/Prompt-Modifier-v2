#include "SequenceNodeStates.h"
#include "canvas/NodeEntity.h"
#include <algorithm>

namespace Core {
namespace Sequence {

// ============================================================================
// PromptSequenceItem
// ============================================================================

QJsonObject PromptSequenceItem::toJson() const {
    QJsonObject obj;
    obj["frameNumber"] = frameNumber;
    obj["sceneNumber"] = sceneNumber;
    obj["sceneTitle"] = QString::fromStdString(sceneTitle);
    obj["prompt"] = QString::fromStdString(prompt);
    obj["videoPrompt"] = QString::fromStdString(videoPrompt);
    obj["context"] = QString::fromStdString(context);
    obj["isChecked"] = isChecked;

    QJsonArray charsArr;
    for (const auto& c : usedCharacters) {
        charsArr.append(QString::fromStdString(c));
    }
    obj["usedCharacters"] = charsArr;
    return obj;
}

PromptSequenceItem PromptSequenceItem::fromJson(const QJsonObject& obj) {
    PromptSequenceItem item;
    if (obj.contains("frameNumber")) item.frameNumber = obj["frameNumber"].toInt();
    if (obj.contains("sceneNumber")) item.sceneNumber = obj["sceneNumber"].toInt();
    if (obj.contains("sceneTitle")) item.sceneTitle = obj["sceneTitle"].toString().toStdString();
    if (obj.contains("prompt")) item.prompt = obj["prompt"].toString().toStdString();
    if (obj.contains("videoPrompt")) item.videoPrompt = obj["videoPrompt"].toString().toStdString();
    if (obj.contains("context")) item.context = obj["context"].toString().toStdString();
    if (obj.contains("isChecked")) item.isChecked = obj["isChecked"].toBool(true);

    if (obj.contains("usedCharacters") && obj["usedCharacters"].isArray()) {
        QJsonArray arr = obj["usedCharacters"].toArray();
        for (const auto& v : arr) {
            item.usedCharacters.push_back(v.toString().toStdString());
        }
    }
    return item;
}

// ============================================================================
// PromptSequenceEditorNodeState
// ============================================================================

void PromptSequenceEditorNodeState::addSourcePrompt(int sceneNumber, const std::string& prompt) {
    PromptSequenceItem item;
    item.frameNumber = static_cast<int>(sourcePrompts.size()) + 1;
    item.sceneNumber = sceneNumber;
    item.sceneTitle = "Scene " + std::to_string(sceneNumber);
    item.prompt = prompt;
    sourcePrompts.push_back(item);
}

void PromptSequenceEditorNodeState::addSourcePrompt(const PromptSequenceItem& item) {
    auto copy = item;
    if (copy.frameNumber <= 0) {
        copy.frameNumber = static_cast<int>(sourcePrompts.size()) + 1;
    }
    sourcePrompts.push_back(copy);
}

void PromptSequenceEditorNodeState::removeSourcePrompt(int index) {
    if (index >= 0 && index < static_cast<int>(sourcePrompts.size())) {
        sourcePrompts.erase(sourcePrompts.begin() + index);
        for (size_t i = 0; i < sourcePrompts.size(); ++i) {
            sourcePrompts[i].frameNumber = static_cast<int>(i) + 1;
        }
        if (selectedFrameIndex >= static_cast<int>(sourcePrompts.size())) {
            selectedFrameIndex = std::max(0, static_cast<int>(sourcePrompts.size()) - 1);
        }
    }
}

void PromptSequenceEditorNodeState::reorderSourcePrompt(int fromIdx, int toIdx) {
    if (fromIdx >= 0 && fromIdx < static_cast<int>(sourcePrompts.size()) &&
        toIdx >= 0 && toIdx < static_cast<int>(sourcePrompts.size()) && fromIdx != toIdx) {
        auto item = sourcePrompts[fromIdx];
        sourcePrompts.erase(sourcePrompts.begin() + fromIdx);
        sourcePrompts.insert(sourcePrompts.begin() + toIdx, item);
        for (size_t i = 0; i < sourcePrompts.size(); ++i) {
            sourcePrompts[i].frameNumber = static_cast<int>(i) + 1;
        }
    }
}

void PromptSequenceEditorNodeState::moveModifiedToSource(int index) {
    if (index < 0) {
        // Move all
        sourcePrompts = modifiedPrompts;
        modifiedPrompts.clear();
    } else if (index >= 0 && index < static_cast<int>(modifiedPrompts.size())) {
        if (index < static_cast<int>(sourcePrompts.size())) {
            sourcePrompts[index] = modifiedPrompts[index];
        } else {
            sourcePrompts.push_back(modifiedPrompts[index]);
        }
    }
}

std::string PromptSequenceEditorNodeState::getCombinedSourcePrompts() const {
    std::string result;
    for (size_t i = 0; i < sourcePrompts.size(); ++i) {
        if (!sourcePrompts[i].isChecked) continue;
        if (!result.empty()) result += "\n";
        result += "Frame " + std::to_string(sourcePrompts[i].frameNumber) + ": " + sourcePrompts[i].prompt;
    }
    return result;
}

std::string PromptSequenceEditorNodeState::getCombinedModifiedPrompts() const {
    std::string result;
    for (size_t i = 0; i < modifiedPrompts.size(); ++i) {
        if (!modifiedPrompts[i].isChecked) continue;
        if (!result.empty()) result += "\n";
        result += "Frame " + std::to_string(modifiedPrompts[i].frameNumber) + ": " + modifiedPrompts[i].prompt;
    }
    return result;
}

QJsonObject PromptSequenceEditorNodeState::toJson() const {
    QJsonObject obj;
    obj["instruction"] = QString::fromStdString(instruction);
    obj["targetLanguage"] = QString::fromStdString(targetLanguage);
    obj["model"] = QString::fromStdString(model);
    obj["styleOverride"] = QString::fromStdString(styleOverride);
    obj["includeVideoPrompts"] = includeVideoPrompts;
    obj["selectedFrameIndex"] = selectedFrameIndex;

    QJsonArray srcArr;
    for (const auto& item : sourcePrompts) {
        srcArr.append(item.toJson());
    }
    obj["sourcePrompts"] = srcArr;

    QJsonArray modArr;
    for (const auto& item : modifiedPrompts) {
        modArr.append(item.toJson());
    }
    obj["modifiedPrompts"] = modArr;

    return obj;
}

PromptSequenceEditorNodeState PromptSequenceEditorNodeState::fromJson(const QJsonObject& obj) {
    PromptSequenceEditorNodeState state;
    if (obj.contains("instruction")) state.instruction = obj["instruction"].toString().toStdString();
    if (obj.contains("targetLanguage")) state.targetLanguage = obj["targetLanguage"].toString().toStdString();
    if (obj.contains("model")) state.model = obj["model"].toString().toStdString();
    if (obj.contains("styleOverride")) state.styleOverride = obj["styleOverride"].toString().toStdString();
    if (obj.contains("includeVideoPrompts")) state.includeVideoPrompts = obj["includeVideoPrompts"].toBool(false);
    if (obj.contains("selectedFrameIndex")) state.selectedFrameIndex = obj["selectedFrameIndex"].toInt(0);

    if (obj.contains("sourcePrompts") && obj["sourcePrompts"].isArray()) {
        QJsonArray arr = obj["sourcePrompts"].toArray();
        for (const auto& v : arr) {
            state.sourcePrompts.push_back(PromptSequenceItem::fromJson(v.toObject()));
        }
    }

    if (obj.contains("modifiedPrompts") && obj["modifiedPrompts"].isArray()) {
        QJsonArray arr = obj["modifiedPrompts"].toArray();
        for (const auto& v : arr) {
            state.modifiedPrompts.push_back(PromptSequenceItem::fromJson(v.toObject()));
        }
    }
    state.selectedFrameIndex=std::clamp(state.selectedFrameIndex,0,std::max(0,static_cast<int>(state.sourcePrompts.size())-1));
    return state;
}

std::string PromptSequenceEditorNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

PromptSequenceEditorNodeState PromptSequenceEditorNodeState::fromJsonString(const std::string& jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    PromptSequenceEditorNodeState fallback;
    fallback.instruction = jsonStr;
    return fallback;
}

PromptSequenceEditorNodeState PromptSequenceEditorNodeState::fromNode(const Canvas::NodeEntity& node) {
    std::string stateJson = node.getProperty("prompt_sequence_state", "");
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
            } else if (obj.contains("sourcePrompts") || obj.contains("instruction")) {
                return fromJson(obj);
            }
        }
    }
    PromptSequenceEditorNodeState state;
    state.instruction = node.getContentText();
    return state;
}

void PromptSequenceEditorNodeState::saveToNode(Canvas::NodeEntity& node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("prompt_sequence_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    std::string combined = getCombinedSourcePrompts();
    node.setContentText(combined.empty() ? instruction : combined);
    node.markDirty();
}

// ============================================================================
// ImageSequenceItem
// ============================================================================

QJsonObject ImageSequenceItem::toJson() const {
    QJsonObject obj;
    obj["frameNumber"] = frameNumber;
    obj["sceneNumber"] = sceneNumber;
    obj["sceneTitle"] = QString::fromStdString(sceneTitle);
    obj["prompt"] = QString::fromStdString(prompt);
    obj["videoPrompt"] = QString::fromStdString(videoPrompt);
    obj["imagePath"] = QString::fromStdString(imagePath);
    obj["status"] = QString::fromStdString(status);
    obj["errorMessage"] = QString::fromStdString(errorMessage);
    obj["isChecked"] = isChecked;
    return obj;
}

ImageSequenceItem ImageSequenceItem::fromJson(const QJsonObject& obj) {
    ImageSequenceItem item;
    if (obj.contains("frameNumber")) item.frameNumber = obj["frameNumber"].toInt();
    if (obj.contains("sceneNumber")) item.sceneNumber = obj["sceneNumber"].toInt();
    if (obj.contains("sceneTitle")) item.sceneTitle = obj["sceneTitle"].toString().toStdString();
    if (obj.contains("prompt")) item.prompt = obj["prompt"].toString().toStdString();
    if (obj.contains("videoPrompt")) item.videoPrompt = obj["videoPrompt"].toString().toStdString();
    if (obj.contains("imagePath")) item.imagePath = obj["imagePath"].toString().toStdString();
    if (obj.contains("status")) item.status = obj["status"].toString().toStdString();
    if (obj.contains("errorMessage")) item.errorMessage = obj["errorMessage"].toString().toStdString();
    if (obj.contains("isChecked")) item.isChecked = obj["isChecked"].toBool(true);
    return item;
}

// ============================================================================
// SequenceCharacterConcept
// ============================================================================

QJsonObject SequenceCharacterConcept::toJson() const {
    QJsonObject obj;
    obj["id"] = QString::fromStdString(id);
    obj["alias"] = QString::fromStdString(alias);
    obj["name"] = QString::fromStdString(name);
    obj["prompt"] = QString::fromStdString(prompt);
    obj["imagePath"] = QString::fromStdString(imagePath);
    obj["description"] = QString::fromStdString(description);
    return obj;
}

SequenceCharacterConcept SequenceCharacterConcept::fromJson(const QJsonObject& obj) {
    SequenceCharacterConcept item;
    if (obj.contains("id")) item.id = obj["id"].toString().toStdString();
    if (obj.contains("alias")) item.alias = obj["alias"].toString().toStdString();
    if (obj.contains("name")) item.name = obj["name"].toString().toStdString();
    if (obj.contains("prompt")) item.prompt = obj["prompt"].toString().toStdString();
    if (obj.contains("imagePath")) item.imagePath = obj["imagePath"].toString().toStdString();
    if (obj.contains("description")) item.description = obj["description"].toString().toStdString();
    return item;
}

// ============================================================================
// ImageSequenceGeneratorNodeState
// ============================================================================

void ImageSequenceGeneratorNodeState::addFrame(int sceneNumber, const std::string& prompt) {
    ImageSequenceItem item;
    item.frameNumber = static_cast<int>(frames.size()) + 1;
    item.sceneNumber = sceneNumber;
    item.sceneTitle = "Scene " + std::to_string(sceneNumber);
    item.prompt = prompt;
    frames.push_back(item);
}

void ImageSequenceGeneratorNodeState::addFrame(const ImageSequenceItem& item) {
    auto copy = item;
    if (copy.frameNumber <= 0) {
        copy.frameNumber = static_cast<int>(frames.size()) + 1;
    }
    frames.push_back(copy);
}

void ImageSequenceGeneratorNodeState::removeFrame(int index) {
    if (index >= 0 && index < static_cast<int>(frames.size())) {
        frames.erase(frames.begin() + index);
        for (size_t i = 0; i < frames.size(); ++i) {
            frames[i].frameNumber = static_cast<int>(i) + 1;
        }
        if (selectedFrameIndex >= static_cast<int>(frames.size())) {
            selectedFrameIndex = std::max(0, static_cast<int>(frames.size()) - 1);
        }
    }
}

void ImageSequenceGeneratorNodeState::clearImages() {
    for (auto& f : frames) {
        f.imagePath.clear();
        f.status = "pending";
        f.errorMessage.clear();
    }
}

void ImageSequenceGeneratorNodeState::clearPrompts() {
    for (auto& f : frames) {
        f.prompt.clear();
        f.videoPrompt.clear();
    }
}

void ImageSequenceGeneratorNodeState::clearAll() {
    frames.clear();
    concepts.clear();
    selectedFrameIndex = 0;
}

std::vector<std::string> ImageSequenceGeneratorNodeState::getGeneratedImagePaths() const {
    std::vector<std::string> result;
    for (const auto& f : frames) {
        if (!f.imagePath.empty()) {
            result.push_back(f.imagePath);
        }
    }
    return result;
}

QJsonObject ImageSequenceGeneratorNodeState::toJson() const {
    QJsonObject obj;
    obj["model"] = QString::fromStdString(model);
    obj["aspectRatio"] = QString::fromStdString(aspectRatio);
    obj["resolution"] = QString::fromStdString(resolution);
    obj["autoCrop169"] = autoCrop169;
    obj["selectedFrameIndex"] = selectedFrameIndex;

    QJsonArray framesArr;
    for (const auto& f : frames) {
        framesArr.append(f.toJson());
    }
    obj["frames"] = framesArr;

    QJsonArray conceptsArr;
    for (const auto& c : concepts) {
        conceptsArr.append(c.toJson());
    }
    obj["concepts"] = conceptsArr;

    return obj;
}

ImageSequenceGeneratorNodeState ImageSequenceGeneratorNodeState::fromJson(const QJsonObject& obj) {
    ImageSequenceGeneratorNodeState state;
    if (obj.contains("model")) state.model = obj["model"].toString().toStdString();
    if (obj.contains("aspectRatio")) state.aspectRatio = obj["aspectRatio"].toString().toStdString();
    if (obj.contains("resolution")) state.resolution = obj["resolution"].toString().toStdString();
    if (obj.contains("autoCrop169")) state.autoCrop169 = obj["autoCrop169"].toBool(false);
    if (obj.contains("selectedFrameIndex")) state.selectedFrameIndex = obj["selectedFrameIndex"].toInt(0);

    if (obj.contains("frames") && obj["frames"].isArray()) {
        QJsonArray arr = obj["frames"].toArray();
        for (const auto& v : arr) {
            state.frames.push_back(ImageSequenceItem::fromJson(v.toObject()));
        }
    }

    if (obj.contains("concepts") && obj["concepts"].isArray()) {
        QJsonArray arr = obj["concepts"].toArray();
        for (const auto& v : arr) {
            state.concepts.push_back(SequenceCharacterConcept::fromJson(v.toObject()));
        }
    }
    state.selectedFrameIndex=std::clamp(state.selectedFrameIndex,0,std::max(0,static_cast<int>(state.frames.size())-1));
    return state;
}

std::string ImageSequenceGeneratorNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

ImageSequenceGeneratorNodeState ImageSequenceGeneratorNodeState::fromJsonString(const std::string& jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    ImageSequenceGeneratorNodeState fallback;
    return fallback;
}

ImageSequenceGeneratorNodeState ImageSequenceGeneratorNodeState::fromNode(const Canvas::NodeEntity& node) {
    std::string stateJson = node.getProperty("image_sequence_state", "");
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
            } else if (obj.contains("frames") || obj.contains("concepts")) {
                return fromJson(obj);
            }
        }
    }
    ImageSequenceGeneratorNodeState state;
    return state;
}

void ImageSequenceGeneratorNodeState::saveToNode(Canvas::NodeEntity& node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("image_sequence_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    auto paths = getGeneratedImagePaths();
    if (!paths.empty()) {
        node.setImagePathA(paths[0]);
        node.setGeneratedSlicePaths(paths);
    }
    node.markDirty();
}

} // namespace Sequence
} // namespace Core
