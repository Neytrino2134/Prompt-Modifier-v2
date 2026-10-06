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
    static PromptProcessorNodeState fromJson(const QJsonObject &obj);
    std::string toJsonString(bool compact = true) const;
    static PromptProcessorNodeState fromJsonString(const std::string &jsonStr);

    static PromptProcessorNodeState fromNode(const Canvas::NodeEntity &node);
    void saveToNode(Canvas::NodeEntity &node) const;

    static std::string getRandomWord(const std::string &lang = "en");
};
} // namespace Text
} // namespace Core
