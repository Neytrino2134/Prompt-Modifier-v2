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
struct PromptSanitizerNodeState {
    std::string sanitizedPrompt;
    bool isSanitizing{false};

    QJsonObject toJson() const;
    static PromptSanitizerNodeState fromJson(const QJsonObject &obj);
    std::string toJsonString(bool compact = true) const;
    static PromptSanitizerNodeState fromJsonString(const std::string &jsonStr);

    static PromptSanitizerNodeState fromNode(const Canvas::NodeEntity &node);
    void saveToNode(Canvas::NodeEntity &node) const;
};
} // namespace Text
} // namespace Core
