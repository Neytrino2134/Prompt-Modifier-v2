#pragma once

#include <string>
#include <vector>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>

namespace Canvas {
class NodeEntity;
}

namespace Core {
namespace Sequence {

struct PromptSequenceItem {
    int frameNumber{1};
    int sceneNumber{1};
    std::string sceneTitle;
    std::string prompt;
    std::string videoPrompt;
    std::string context;
    std::vector<std::string> usedCharacters;
    bool isChecked{true};

    QJsonObject toJson() const;
    static PromptSequenceItem fromJson(const QJsonObject& obj);
};

struct PromptSequenceEditorNodeState {
    std::string instruction;
    std::vector<PromptSequenceItem> sourcePrompts;
    std::vector<PromptSequenceItem> modifiedPrompts;
    std::string targetLanguage{"en"};
    std::string model{"flash"};
    std::string styleOverride;
    bool includeVideoPrompts{false};
    int selectedFrameIndex{0};
    bool isModifying{false};

    void addSourcePrompt(int sceneNumber = 1, const std::string& prompt = "");
    void addSourcePrompt(const PromptSequenceItem& item);
    void removeSourcePrompt(int index);
    void reorderSourcePrompt(int fromIdx, int toIdx);
    void moveModifiedToSource(int index = -1);

    std::string getCombinedSourcePrompts() const;
    std::string getCombinedModifiedPrompts() const;

    QJsonObject toJson() const;
    static PromptSequenceEditorNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static PromptSequenceEditorNodeState fromJsonString(const std::string& jsonStr);

    static PromptSequenceEditorNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;
};

struct ImageSequenceItem {
    int frameNumber{1};
    int sceneNumber{1};
    std::string sceneTitle;
    std::string prompt;
    std::string videoPrompt;
    std::string imagePath;
    std::string status{"pending"}; // "pending", "generating", "completed", "error"
    std::string errorMessage;
    bool isChecked{true};

    QJsonObject toJson() const;
    static ImageSequenceItem fromJson(const QJsonObject& obj);
};

struct SequenceCharacterConcept {
    std::string id;
    std::string alias;
    std::string name;
    std::string prompt;
    std::string imagePath;
    std::string description;

    QJsonObject toJson() const;
    static SequenceCharacterConcept fromJson(const QJsonObject& obj);
};

struct ImageSequenceGeneratorNodeState {
    std::vector<ImageSequenceItem> frames;
    std::vector<SequenceCharacterConcept> concepts;
    std::string model{"flash"};
    std::string aspectRatio{"16:9"};
    std::string resolution{"1024x1024"};
    bool autoCrop169{false};
    int selectedFrameIndex{0};
    bool isGenerating{false};

    void addFrame(int sceneNumber = 1, const std::string& prompt = "");
    void addFrame(const ImageSequenceItem& item);
    void removeFrame(int index);
    void clearImages();
    void clearPrompts();
    void clearAll();

    std::vector<std::string> getGeneratedImagePaths() const;

    QJsonObject toJson() const;
    static ImageSequenceGeneratorNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static ImageSequenceGeneratorNodeState fromJsonString(const std::string& jsonStr);

    static ImageSequenceGeneratorNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;
};

} // namespace Sequence
} // namespace Core
