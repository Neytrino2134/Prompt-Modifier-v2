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
    std::string activeTab{"standard"}; // "standard" (Prompt Enhancer) or "multiview"
    std::string inputPrompt;
    std::string prompt; // Enhanced result prompt
    bool safePrompt{true};
    bool technicalPrompt{false};
    std::string model{"flash"}; // "flash" or "pro"
    bool isEnhancing{false};

    // Multiview Prompt Generator: a local image path, the architect instruction and its result.
    std::string multiviewInputImage;
    std::string multiviewPrompt{defaultMultiviewPrompt()};
    std::string multiviewOutput;
    std::string multiviewModel{"flash"};

    bool isMultiview() const { return activeTab == "multiview"; }
    static const std::string &defaultMultiviewPrompt();

    QJsonObject toJson() const;
    static PromptProcessorNodeState fromJson(const QJsonObject &obj);
    std::string toJsonString(bool compact = true) const;
    static PromptProcessorNodeState fromJsonString(const std::string &jsonStr);

    static PromptProcessorNodeState fromNode(const Canvas::NodeEntity &node);
    void saveToNode(Canvas::NodeEntity &node) const;

    static std::string getRandomWord(const std::string &lang = "en");
};
} // namespace Text
} // namespace Core
