#include "TextNodeStates.h"
#include "../../canvas/NodeEntity.h"
#include <QRandomGenerator>
#include <QStringList>

namespace Core {
namespace Text {

// ============================================================================
// PromptProcessorNodeState
// ============================================================================

QJsonObject PromptProcessorNodeState::toJson() const {
    QJsonObject obj;
    obj["inputPrompt"] = QString::fromStdString(inputPrompt);
    obj["prompt"] = QString::fromStdString(prompt);
    obj["safePrompt"] = safePrompt;
    obj["technicalPrompt"] = technicalPrompt;
    obj["model"] = QString::fromStdString(model);
    return obj;
}

PromptProcessorNodeState PromptProcessorNodeState::fromJson(const QJsonObject& obj) {
    PromptProcessorNodeState state;
    if (obj.contains("inputPrompt")) {
        state.inputPrompt = obj["inputPrompt"].toString().toStdString();
    }
    if (obj.contains("prompt")) {
        state.prompt = obj["prompt"].toString().toStdString();
    }
    if (obj.contains("safePrompt")) {
        state.safePrompt = obj["safePrompt"].toBool(true);
    }
    if (obj.contains("technicalPrompt")) {
        state.technicalPrompt = obj["technicalPrompt"].toBool(false);
    }
    if (obj.contains("model")) {
        QString m = obj["model"].toString();
        if (m.contains("pro", Qt::CaseInsensitive)) {
            state.model = "pro";
        } else {
            state.model = "flash";
        }
    }
    return state;
}

std::string PromptProcessorNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

PromptProcessorNodeState PromptProcessorNodeState::fromJsonString(const std::string& jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    // Fallback: if not JSON, treat raw text as input prompt
    PromptProcessorNodeState fallback;
    fallback.inputPrompt = jsonStr;
    return fallback;
}

PromptProcessorNodeState PromptProcessorNodeState::fromNode(const Canvas::NodeEntity& node) {
    // 1. Try react_original_node
    std::string origJson = node.getProperty("react_original_node", "");
    if (!origJson.empty()) {
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(origJson), &err);
        if (err.error == QJsonParseError::NoError && doc.isObject()) {
            QJsonObject obj = doc.object();
            if (obj.contains("value") && obj["value"].isString()) {
                std::string valStr = obj["value"].toString().toStdString();
                if (!valStr.empty()) {
                    return fromJsonString(valStr);
                }
            } else if (obj.contains("inputPrompt") || obj.contains("prompt")) {
                return fromJson(obj);
            }
        }
    }

    // 2. Try prompt_processor_state
    std::string stateJson = node.getProperty("prompt_processor_state", "");
    if (!stateJson.empty()) {
        return fromJsonString(stateJson);
    }

    // 3. Extract from individual properties and content text
    PromptProcessorNodeState state;
    state.inputPrompt = node.getProperty("input_prompt", node.getContentText());
    state.prompt = node.getProperty("instructions", node.getProperty("prompt", ""));
    state.safePrompt = (node.getProperty("safe_prompt", "true") != "false");
    state.technicalPrompt = (node.getProperty("technical_prompt", "false") == "true");
    state.model = node.getProperty("model", "flash");
    return state;
}

void PromptProcessorNodeState::saveToNode(Canvas::NodeEntity& node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("prompt_processor_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setProperty("input_prompt", inputPrompt);
    node.setProperty("instructions", prompt);
    node.setProperty("prompt", prompt);
    node.setProperty("safe_prompt", safePrompt ? "true" : "false");
    node.setProperty("technical_prompt", technicalPrompt ? "true" : "false");
    node.setProperty("model", model);

    // Keep node content synchronized with inputPrompt so content field edits input
    node.setContentText(inputPrompt);
    node.markDirty();
}

std::string PromptProcessorNodeState::getRandomWord(const std::string& lang) {
    static const QStringList enSubjects = {
        "a majestic lion", "a futuristic robot", "a wise old wizard", "a curious alien",
        "a brave knight", "a mythical dragon", "a cyberpunk detective", "a goddess of nature",
        "a talking squirrel", "an ancient golem", "a pirate captain", "a stealthy ninja",
        "a lonely astronaut", "a phantom queen", "a clockwork beast"
    };
    static const QStringList enObjects = {
        "a glowing crystal", "an enchanted sword", "a rusty key", "a mysterious book",
        "a floating lantern", "a time-traveling watch", "a powerful artifact", "a forgotten map",
        "a steampunk airship", "a magical potion", "a shard of a fallen star", "the crown of a forgotten king"
    };
    static const QStringList enActions = {
        "exploring a hidden cave", "casting a powerful spell", "flying through the clouds",
        "solving a complex puzzle", "standing on a cliff edge", "sailing across a stormy sea",
        "building a futuristic city", "meditating in a peaceful forest", "leading an army into battle",
        "discovering a lost secret", "dancing in the moonlight"
    };
    static const QStringList enEnvironments = {
        "in a neon-lit cyberpunk city", "in an enchanted forest at night", "on a volcanic planet",
        "in a lost underwater city", "in a grand gothic castle", "in a tranquil zen garden",
        "on a floating island in the sky", "in a post-apocalyptic wasteland", "inside a massive spaceship",
        "at the edge of a black hole", "in a victorian-era library"
    };

    static const QStringList ruSubjects = {
        "величественный лев", "футуристический робот", "мудрый старый волшебник", "любопытный инопланетянин",
        "храбрый рыцарь", "мифический дракон", "киберпанк-детектив", "богиня природы",
        "говорящая белка", "древний голем", "пиратский капитан", "скрытный ниндзя",
        "одинокий астронавт", "королева-призрак", "заводной зверь"
    };
    static const QStringList ruActions = {
        "исследует скрытую пещеру", "произносит мощное заклинание", "летит сквозь облака",
        "решает сложную головоломку", "стоит на краю утеса", "плывет по штормовому морю",
        "строит футуристический город", "медитирует в мирном лесу", "ведет армию в бой",
        "раскрывает древнюю тайну", "танцует в лунном свете"
    };
    static const QStringList ruEnvironments = {
        "в неоновом киберпанк-городе", "в зачарованном лесу ночью", "на вулканической планете",
        "в затерянном подводном городе", "в грандиозном готическом замке", "в безмятежном дзен-саду",
        "на парящем острове в небе", "в постапокалиптической пустоши", "внутри огромного космического корабля",
        "на краю черной дыры", "в библиотеке викторианской эпохи"
    };

    auto* rng = QRandomGenerator::global();
    if (lang == "ru") {
        QString s = ruSubjects[rng->bounded(ruSubjects.size())];
        QString a = ruActions[rng->bounded(ruActions.size())];
        QString e = ruEnvironments[rng->bounded(ruEnvironments.size())];
        return QString("%1, %2 %3").arg(s, a, e).toStdString();
    } else {
        QString s = enSubjects[rng->bounded(enSubjects.size())];
        QString a = enActions[rng->bounded(enActions.size())];
        QString e = enEnvironments[rng->bounded(enEnvironments.size())];
        return QString("%1, %2 %3").arg(s, a, e).toStdString();
    }
}

// ============================================================================
// PromptSanitizerNodeState
// ============================================================================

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

// ============================================================================
// TranslatorNodeState
// ============================================================================

static const std::vector<TranslatorLanguage> s_supportedLanguages = {
    {"ru", "Russian", "🇷🇺"},
    {"en", "English", "🇬🇧"},
    {"es", "Spanish", "🇪🇸"},
    {"fr", "French", "🇫🇷"},
    {"de", "German", "🇩🇪"},
    {"it", "Italian", "🇮🇹"},
    {"pt", "Portuguese", "🇵🇹"},
    {"zh", "Chinese", "🇨🇳"},
    {"ja", "Japanese", "🇯🇵"},
    {"ko", "Korean", "🇰🇷"},
    {"uz", "Uzbek", "🇺🇿"}
};

const std::vector<TranslatorLanguage>& TranslatorNodeState::getSupportedLanguages() {
    return s_supportedLanguages;
}

const TranslatorLanguage* TranslatorNodeState::findLanguage(const std::string& code) {
    for (const auto& lang : s_supportedLanguages) {
        if (lang.code == code) return &lang;
    }
    return nullptr;
}

std::string TranslatorNodeState::getNextLanguageCode(const std::string& currentCode) {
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

TranslatorNodeState TranslatorNodeState::fromJson(const QJsonObject& obj) {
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

TranslatorNodeState TranslatorNodeState::fromJsonString(const std::string& jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    TranslatorNodeState fallback;
    fallback.inputText = jsonStr;
    return fallback;
}

TranslatorNodeState TranslatorNodeState::fromNode(const Canvas::NodeEntity& node) {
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

void TranslatorNodeState::saveToNode(Canvas::NodeEntity& node) const {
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

// ============================================================================
// PromptAnalyzerNodeState
// ============================================================================

QJsonObject PromptAnalyzerNodeState::toJson() const {
    QJsonObject obj;
    obj["environment"] = QString::fromStdString(environment);
    QJsonArray charsArr;
    for (const auto& ch : characters) {
        charsArr.append(QString::fromStdString(ch));
    }
    obj["characters"] = charsArr;
    obj["action"] = QString::fromStdString(action);
    obj["emotion"] = QString::fromStdString(emotion);
    obj["style"] = QString::fromStdString(style);
    obj["softPrompt"] = softPrompt;
    return obj;
}

PromptAnalyzerNodeState PromptAnalyzerNodeState::fromJson(const QJsonObject& obj) {
    PromptAnalyzerNodeState state;
    if (obj.contains("environment")) state.environment = obj["environment"].toString().toStdString();
    if (obj.contains("characters") && obj["characters"].isArray()) {
        for (const auto& val : obj["characters"].toArray()) {
            state.characters.push_back(val.toString().toStdString());
        }
    }
    if (obj.contains("action")) state.action = obj["action"].toString().toStdString();
    if (obj.contains("emotion")) state.emotion = obj["emotion"].toString().toStdString();
    if (obj.contains("style")) state.style = obj["style"].toString().toStdString();
    if (obj.contains("softPrompt")) state.softPrompt = obj["softPrompt"].toBool(false);
    return state;
}

std::string PromptAnalyzerNodeState::getCombinedPrompt() const {
    std::vector<std::string> parts;
    if (!characters.empty()) {
        std::string charList;
        for (size_t i = 0; i < characters.size(); ++i) {
            if (i > 0) charList += ", ";
            charList += characters[i];
        }
        parts.push_back(charList);
    }
    if (!action.empty()) parts.push_back(action);
    if (!environment.empty()) parts.push_back(environment);
    if (!emotion.empty()) parts.push_back(emotion);
    if (!style.empty()) parts.push_back(style);

    std::string combined;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) combined += ", ";
        combined += parts[i];
    }
    return combined;
}

std::string PromptAnalyzerNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

PromptAnalyzerNodeState PromptAnalyzerNodeState::fromJsonString(const std::string& jsonStr) {
    QString qstr = QString::fromStdString(jsonStr).trimmed();
    if (qstr.startsWith("```json")) {
        qstr.remove(0, 7);
        if (qstr.endsWith("```")) qstr.chop(3);
        qstr = qstr.trimmed();
    } else if (qstr.startsWith("```")) {
        qstr.remove(0, 3);
        if (qstr.endsWith("```")) qstr.chop(3);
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

PromptAnalyzerNodeState PromptAnalyzerNodeState::fromNode(const Canvas::NodeEntity& node) {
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
    if (!charProp.empty()) state.characters.push_back(charProp);
    state.action = node.getProperty("action", "");
    state.emotion = node.getProperty("emotion", "");
    state.style = node.getProperty("style", "");
    state.softPrompt = (node.getProperty("soft_prompt", "false") == "true");
    return state;
}

void PromptAnalyzerNodeState::saveToNode(Canvas::NodeEntity& node) const {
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

// ============================================================================
// ImageAnalyzerNodeState
// ============================================================================

QJsonObject ImageAnalyzerNodeState::toJson() const {
    QJsonObject obj;
    obj["image"] = QString::fromStdString(imagePath);
    obj["description"] = QString::fromStdString(description);
    obj["softPrompt"] = softPrompt;
    return obj;
}

ImageAnalyzerNodeState ImageAnalyzerNodeState::fromJson(const QJsonObject& obj) {
    ImageAnalyzerNodeState state;
    if (obj.contains("image") && obj["image"].isString()) state.imagePath = obj["image"].toString().toStdString();
    if (obj.contains("image_path") && obj["image_path"].isString()) state.imagePath = obj["image_path"].toString().toStdString();
    if (obj.contains("description")) state.description = obj["description"].toString().toStdString();
    if (obj.contains("softPrompt")) state.softPrompt = obj["softPrompt"].toBool(false);
    return state;
}

std::string ImageAnalyzerNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

ImageAnalyzerNodeState ImageAnalyzerNodeState::fromJsonString(const std::string& jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    ImageAnalyzerNodeState fallback;
    fallback.description = jsonStr;
    return fallback;
}

ImageAnalyzerNodeState ImageAnalyzerNodeState::fromNode(const Canvas::NodeEntity& node) {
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

void ImageAnalyzerNodeState::saveToNode(Canvas::NodeEntity& node) const {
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

// ============================================================================
// DataReaderNodeState
// ============================================================================

QJsonObject DataReaderNodeState::toJson() const {
    QJsonObject obj;
    obj["text"] = QString::fromStdString(text);
    QJsonArray imgsArr;
    for (const auto& img : images) {
        imgsArr.append(QString::fromStdString(img));
    }
    obj["images"] = imgsArr;
    if (!mediaUrl.empty()) obj["mediaUrl"] = QString::fromStdString(mediaUrl);
    obj["mediaType"] = QString::fromStdString(mediaType);
    obj["selectedImageIndex"] = selectedImageIndex;
    return obj;
}

DataReaderNodeState DataReaderNodeState::fromJson(const QJsonObject& obj) {
    DataReaderNodeState state;
    if (obj.contains("text")) state.text = obj["text"].toString().toStdString();
    if (obj.contains("images") && obj["images"].isArray()) {
        for (const auto& val : obj["images"].toArray()) {
            state.images.push_back(val.toString().toStdString());
        }
    } else if (obj.contains("image") && obj["image"].isString()) {
        state.images.push_back(obj["image"].toString().toStdString());
    }
    if (obj.contains("mediaUrl")) state.mediaUrl = obj["mediaUrl"].toString().toStdString();
    if (obj.contains("mediaType")) state.mediaType = obj["mediaType"].toString().toStdString();
    if (obj.contains("selectedImageIndex")) state.selectedImageIndex = obj["selectedImageIndex"].toInt(0);
    return state;
}

std::string DataReaderNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

DataReaderNodeState DataReaderNodeState::fromJsonString(const std::string& jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    DataReaderNodeState fallback;
    fallback.text = jsonStr;
    return fallback;
}

DataReaderNodeState DataReaderNodeState::fromNode(const Canvas::NodeEntity& node) {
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

void DataReaderNodeState::saveToNode(Canvas::NodeEntity& node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("data_reader_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setContentText(text);
    node.markDirty();
}

// ============================================================================
// NoteNodeState
// ============================================================================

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
    for (const auto& ref : references) {
        QJsonObject r;
        r["id"] = QString::fromStdString(ref.id);
        r["image"] = QString::fromStdString(ref.image);
        r["caption"] = QString::fromStdString(ref.caption);
        refsArr.append(r);
    }
    obj["references"] = refsArr;

    return obj;
}

NoteNodeState NoteNodeState::fromJson(const QJsonObject& obj) {
    NoteNodeState state;
    if (obj.contains("text")) state.text = obj["text"].toString().toStdString();
    if (obj.contains("activeTab")) state.activeTab = obj["activeTab"].toString("note").toStdString();
    if (obj.contains("isMinimal")) state.isMinimal = obj["isMinimal"].toBool(false);

    if (obj.contains("style") && obj["style"].isObject()) {
        QJsonObject s = obj["style"].toObject();
        if (s.contains("fontSize")) state.style.fontSize = s["fontSize"].toInt(14);
        if (s.contains("color")) state.style.color = s["color"].toString("#ffffff").toStdString();
        if (s.contains("isBold")) state.style.isBold = s["isBold"].toBool(false);
        if (s.contains("isItalic")) state.style.isItalic = s["isItalic"].toBool(false);
        if (s.contains("textAlign")) state.style.textAlign = s["textAlign"].toString("left").toStdString();
    }

    if (obj.contains("references") && obj["references"].isArray()) {
        for (const auto& val : obj["references"].toArray()) {
            QJsonObject r = val.toObject();
            NoteReferenceItem item;
            item.id = r["id"].toString().toStdString();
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

NoteNodeState NoteNodeState::fromJsonString(const std::string& jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    NoteNodeState fallback;
    fallback.text = jsonStr;
    return fallback;
}

NoteNodeState NoteNodeState::fromNode(const Canvas::NodeEntity& node) {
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

void NoteNodeState::saveToNode(Canvas::NodeEntity& node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("note_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setProperty("active_tab", activeTab);
    node.setContentText(text);
    node.markDirty();
}

void NoteNodeState::shuffleReferences() {
    if (references.size() < 2) return;
    for (size_t i = references.size() - 1; i > 0; --i) {
        size_t j = static_cast<size_t>(rand()) % (i + 1);
        std::swap(references[i], references[j]);
    }
}

} // namespace Text
} // namespace Core
