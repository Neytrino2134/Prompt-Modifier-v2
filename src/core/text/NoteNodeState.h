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
    static NoteNodeState fromJson(const QJsonObject &obj);
    std::string toJsonString(bool compact = true) const;
    static NoteNodeState fromJsonString(const std::string &jsonStr);

    static NoteNodeState fromNode(const Canvas::NodeEntity &node);
    void saveToNode(Canvas::NodeEntity &node) const;

    void shuffleReferences();
};
} // namespace Text
} // namespace Core
