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

struct PromptProcessorNodeState {
    std::string inputPrompt;
    std::string prompt; // Enhanced result prompt
    bool safePrompt{true};
    bool technicalPrompt{false};
    std::string model{"flash"}; // "flash" or "pro"
    bool isEnhancing{false};

    QJsonObject toJson() const;
    static PromptProcessorNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static PromptProcessorNodeState fromJsonString(const std::string& jsonStr);

    static PromptProcessorNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;

    static std::string getRandomWord(const std::string& lang = "en");
};

struct PromptSanitizerNodeState {
    std::string sanitizedPrompt;
    bool isSanitizing{false};

    QJsonObject toJson() const;
    static PromptSanitizerNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static PromptSanitizerNodeState fromJsonString(const std::string& jsonStr);

    static PromptSanitizerNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;
};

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
    static TranslatorNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static TranslatorNodeState fromJsonString(const std::string& jsonStr);

    static TranslatorNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;

    static const std::vector<TranslatorLanguage>& getSupportedLanguages();
    static const TranslatorLanguage* findLanguage(const std::string& code);
    static std::string getNextLanguageCode(const std::string& currentCode);
};

struct PromptAnalyzerNodeState {
    std::string environment;
    std::vector<std::string> characters;
    std::string action;
    std::string emotion;
    std::string style;
    bool softPrompt{false};
    bool isAnalyzing{false};

    std::string getCombinedPrompt() const;

    QJsonObject toJson() const;
    static PromptAnalyzerNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static PromptAnalyzerNodeState fromJsonString(const std::string& jsonStr);

    static PromptAnalyzerNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;
};

struct ImageAnalyzerNodeState {
    std::string imagePath;
    std::string description;
    bool softPrompt{false};
    bool isAnalyzing{false};

    QJsonObject toJson() const;
    static ImageAnalyzerNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static ImageAnalyzerNodeState fromJsonString(const std::string& jsonStr);

    static ImageAnalyzerNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;
};

struct DataReaderNodeState {
    std::string text;
    std::vector<std::string> images;
    std::string mediaUrl;
    std::string mediaType{"video"};
    int selectedImageIndex{0};

    QJsonObject toJson() const;
    static DataReaderNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static DataReaderNodeState fromJsonString(const std::string& jsonStr);

    static DataReaderNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;
};

struct NoteReferenceItem {
    std::string id;
    std::string image;
    std::string caption;
};

struct NoteStyle {
    int fontSize{14};
    std::string color{"#ffffff"};
    bool isBold{false};
    bool isItalic{false};
    std::string textAlign{"left"};
};

struct NoteNodeState {
    std::string text;
    std::vector<NoteReferenceItem> references;
    std::string activeTab{"note"}; // "note" or "reference"
    bool isMinimal{false};
    NoteStyle style;

    QJsonObject toJson() const;
    static NoteNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static NoteNodeState fromJsonString(const std::string& jsonStr);

    static NoteNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;

    void shuffleReferences();
};

} // namespace Text
} // namespace Core
