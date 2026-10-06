#pragma once

#include <string>
#include <vector>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QString>

namespace Canvas {
class NodeEntity;
}

namespace Core {
namespace Text {
struct TranslatorLanguage {
    std::string code;
    std::string name;
    std::string flag;
};

struct TranslatorNodeState {
    std::string inputText;
    std::string targetLanguage{"ru"};
    std::string translatedText;
    std::string model{"flash"}; // "flash" or "pro"
    std::string image;          // Base64 or image file path
    bool isTranslating{false};

    QJsonObject toJson() const;
    static TranslatorNodeState fromJson(const QJsonObject &obj);
    std::string toJsonString(bool compact = true) const;
    static TranslatorNodeState fromJsonString(const std::string &jsonStr);

    static TranslatorNodeState fromNode(const Canvas::NodeEntity &node);
    void saveToNode(Canvas::NodeEntity &node) const;

    static const std::vector<TranslatorLanguage> &getSupportedLanguages();
    static const TranslatorLanguage *findLanguage(const std::string &code);
    static std::string getNextLanguageCode(const std::string &currentCode);
};
} // namespace Text
} // namespace Core
