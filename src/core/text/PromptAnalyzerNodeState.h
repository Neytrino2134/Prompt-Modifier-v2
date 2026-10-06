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
    static PromptAnalyzerNodeState fromJson(const QJsonObject &obj);
    std::string toJsonString(bool compact = true) const;
    static PromptAnalyzerNodeState fromJsonString(const std::string &jsonStr);

    static PromptAnalyzerNodeState fromNode(const Canvas::NodeEntity &node);
    void saveToNode(Canvas::NodeEntity &node) const;
};
} // namespace Text
} // namespace Core
