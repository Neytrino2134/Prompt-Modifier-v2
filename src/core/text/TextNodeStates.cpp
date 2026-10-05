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

std::string PromptAnalyzerNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

PromptAnalyzerNodeState PromptAnalyzerNodeState::fromJsonString(const std::string& jsonStr) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    return PromptAnalyzerNodeState();
}

PromptAnalyzerNodeState PromptAnalyzerNodeState::fromNode(const Canvas::NodeEntity& node) {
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

    std::string stateJson = node.getProperty("prompt_analyzer_state", "");
    if (!stateJson.empty()) {
        return fromJsonString(stateJson);
    }

    PromptAnalyzerNodeState state;
    state.softPrompt = (node.getProperty("soft_prompt", "false") == "true");
    return state;
}

void PromptAnalyzerNodeState::saveToNode(Canvas::NodeEntity& node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("prompt_analyzer_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setProperty("soft_prompt", softPrompt ? "true" : "false");
    node.markDirty();
}

} // namespace Text
} // namespace Core
