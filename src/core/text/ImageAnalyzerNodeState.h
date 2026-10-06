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
struct ImageAnalyzerNodeState {
    std::string imagePath;
    std::string description;
    bool softPrompt{false};
    bool isAnalyzing{false};

    QJsonObject toJson() const;
    static ImageAnalyzerNodeState fromJson(const QJsonObject &obj);
    std::string toJsonString(bool compact = true) const;
    static ImageAnalyzerNodeState fromJsonString(const std::string &jsonStr);

    static ImageAnalyzerNodeState fromNode(const Canvas::NodeEntity &node);
    void saveToNode(Canvas::NodeEntity &node) const;
};
} // namespace Text
} // namespace Core
