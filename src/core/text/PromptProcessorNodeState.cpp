#include "TextNodeStatesSupport.h"
#include "MultiviewPromptDefault.h"

namespace Core {
namespace Text {

const std::string &PromptProcessorNodeState::defaultMultiviewPrompt() {
    static const std::string value(kDefaultMultiviewPrompt);
    return value;
}

static std::string normalizedTextModel(const QString &model) {
    return model.contains("pro", Qt::CaseInsensitive) ? "pro" : "flash";
}

QJsonObject PromptProcessorNodeState::toJson() const {
    QJsonObject obj;
    obj["activeTab"] = QString::fromStdString(activeTab);
    obj["inputPrompt"] = QString::fromStdString(inputPrompt);
    obj["prompt"] = QString::fromStdString(prompt);
    obj["safePrompt"] = safePrompt;
    obj["technicalPrompt"] = technicalPrompt;
    obj["model"] = QString::fromStdString(model);
    obj["multiviewInputImage"] = QString::fromStdString(multiviewInputImage);
    obj["multiviewOutput"] = QString::fromStdString(multiviewOutput);
    obj["multiviewModel"] = QString::fromStdString(multiviewModel);
    // The stock instruction is long: it is stored only once the user has changed it.
    if (multiviewPrompt != defaultMultiviewPrompt())
        obj["multiviewPrompt"] = QString::fromStdString(multiviewPrompt);
    return obj;
}

PromptProcessorNodeState PromptProcessorNodeState::fromJson(const QJsonObject &obj) {
    PromptProcessorNodeState state;
    if (obj["activeTab"].toString() == "multiview" || obj["mode"].toString() == "multiview")
        state.activeTab = "multiview";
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
    if (obj.contains("model"))
        state.model = normalizedTextModel(obj["model"].toString());
    const QString mvModel = obj["multiviewModel"].toString();
    state.multiviewModel = mvModel.isEmpty() ? state.model : normalizedTextModel(mvModel);
    QString image = obj["multiviewInputImage"].toString();
    if (image.isEmpty())
        image = obj["image"].toString();
    state.multiviewInputImage = image.toStdString();
    if (obj["multiviewPrompt"].isString())
        state.multiviewPrompt = obj["multiviewPrompt"].toString().toStdString();
    state.multiviewOutput = obj["multiviewOutput"].toString().toStdString();
    if (state.multiviewOutput.empty() && state.isMultiview())
        state.multiviewOutput = state.prompt;
    return state;
}

std::string PromptProcessorNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

PromptProcessorNodeState PromptProcessorNodeState::fromJsonString(const std::string &jsonStr) {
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

PromptProcessorNodeState PromptProcessorNodeState::fromNode(const Canvas::NodeEntity &node) {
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

void PromptProcessorNodeState::saveToNode(Canvas::NodeEntity &node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("prompt_processor_state", jsonStr);
    node.setProperty("react_original_node", jsonStr);
    node.setProperty("input_prompt", inputPrompt);
    node.setProperty("instructions", prompt);
    node.setProperty("prompt", prompt);
    node.setProperty("safe_prompt", safePrompt ? "true" : "false");
    node.setProperty("technical_prompt", technicalPrompt ? "true" : "false");
    node.setProperty("model", model);
    // Read on every paint and port lookup, where parsing the state would be wasteful.
    node.setProperty("prompt_processor_tab", activeTab);
    node.setProperty("prompt_processor_local_image", multiviewInputImage);

    // Keep node content synchronized with inputPrompt so content field edits input
    node.setContentText(inputPrompt);
    node.markDirty();
}

std::string PromptProcessorNodeState::getRandomWord(const std::string &lang) {
    static const QStringList enSubjects = {
        "a majestic lion",    "a futuristic robot", "a wise old wizard",     "a curious alien",
        "a brave knight",     "a mythical dragon",  "a cyberpunk detective", "a goddess of nature",
        "a talking squirrel", "an ancient golem",   "a pirate captain",      "a stealthy ninja",
        "a lonely astronaut", "a phantom queen",    "a clockwork beast"};
    static const QStringList enObjects = {
        "a glowing crystal",   "an enchanted sword",       "a rusty key",
        "a mysterious book",   "a floating lantern",       "a time-traveling watch",
        "a powerful artifact", "a forgotten map",          "a steampunk airship",
        "a magical potion",    "a shard of a fallen star", "the crown of a forgotten king"};
    static const QStringList enActions = {
        "exploring a hidden cave",    "casting a powerful spell",        "flying through the clouds",
        "solving a complex puzzle",   "standing on a cliff edge",        "sailing across a stormy sea",
        "building a futuristic city", "meditating in a peaceful forest", "leading an army into battle",
        "discovering a lost secret",  "dancing in the moonlight"};
    static const QStringList enEnvironments = {
        "in a neon-lit cyberpunk city",    "in an enchanted forest at night", "on a volcanic planet",
        "in a lost underwater city",       "in a grand gothic castle",        "in a tranquil zen garden",
        "on a floating island in the sky", "in a post-apocalyptic wasteland", "inside a massive spaceship",
        "at the edge of a black hole",     "in a victorian-era library"};

    static const QStringList ruSubjects = {
        "величественный лев", "футуристический робот", "мудрый старый волшебник", "любопытный инопланетянин",
        "храбрый рыцарь",     "мифический дракон",     "киберпанк-детектив",      "богиня природы",
        "говорящая белка",    "древний голем",         "пиратский капитан",       "скрытный ниндзя",
        "одинокий астронавт", "королева-призрак",      "заводной зверь"};
    static const QStringList ruActions = {
        "исследует скрытую пещеру",     "произносит мощное заклинание", "летит сквозь облака",
        "решает сложную головоломку",   "стоит на краю утеса",          "плывет по штормовому морю",
        "строит футуристический город", "медитирует в мирном лесу",     "ведет армию в бой",
        "раскрывает древнюю тайну",     "танцует в лунном свете"};
    static const QStringList ruEnvironments = {"в неоновом киберпанк-городе",
                                               "в зачарованном лесу ночью",
                                               "на вулканической планете",
                                               "в затерянном подводном городе",
                                               "в грандиозном готическом замке",
                                               "в безмятежном дзен-саду",
                                               "на парящем острове в небе",
                                               "в постапокалиптической пустоши",
                                               "внутри огромного космического корабля",
                                               "на краю черной дыры",
                                               "в библиотеке викторианской эпохи"};

    auto *rng = QRandomGenerator::global();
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

} // namespace Text
} // namespace Core
