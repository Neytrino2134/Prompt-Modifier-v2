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
struct DataReaderNodeState {
    std::string text;
    std::vector<std::string> images;
    std::string mediaUrl;
    std::vector<std::string> mediaFiles;
    std::string mediaType{"video"};
    int selectedImageIndex{0};

    QJsonObject toJson() const;
    static DataReaderNodeState fromJson(const QJsonObject &obj);
    std::string toJsonString(bool compact = true) const;
    static DataReaderNodeState fromJsonString(const std::string &jsonStr);

    static DataReaderNodeState fromNode(const Canvas::NodeEntity &node);
    void saveToNode(Canvas::NodeEntity &node) const;
};
} // namespace Text
} // namespace Core
