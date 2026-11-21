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
namespace Chat {

struct ChatAttachment {
    std::string name;
    std::string type;
    std::string data; // File path or "data:image/...;base64,..."

    QJsonObject toJson() const;
    static ChatAttachment fromJson(const QJsonObject& obj);
};

struct ChatMessage {
    std::string role; // "user" or "model"
    std::string content;
    std::vector<std::string> images; // image paths or base64 data URLs
    std::vector<std::string> groundingSources; // URLs or source titles
    std::string model; // model id that wrote an assistant message (history stays valid across providers)

    QJsonObject toJson() const;
    static ChatMessage fromJson(const QJsonObject& obj);
};

struct ChatPersona {
    std::string id;
    std::string label;
    std::string description;
    std::string systemPrompt;

    static const std::vector<ChatPersona>& getAvailablePersonas();
    static const ChatPersona* findPersona(const std::string& id);
};

struct ChatNodeState {
    std::vector<ChatMessage> messages;
    std::string currentInput;
    std::string style{"general"};
    std::vector<ChatAttachment> attachments;
    std::string model{"flash"}; // "flash", "pro", or full model identifier
    std::string lastPrompt;
    bool useSearch{false};
    float scrollOffsetY{0.0f};

    QJsonObject toJson() const;
    static ChatNodeState fromJson(const QJsonObject& obj);
    std::string toJsonString(bool compact = true) const;
    static ChatNodeState fromJsonString(const std::string& jsonStr);

    static ChatNodeState fromNode(const Canvas::NodeEntity& node);
    void saveToNode(Canvas::NodeEntity& node) const;

    std::string getResolvedModelName() const; // model id that will receive the next turn (Google or OpenAI)
    bool usesOpenAi() const;
    std::string getSystemInstruction() const;
    static std::string extractPromptBlock(const std::string& text);
};

// Parsed state for painting and hover: the JSON is parsed again only when the node's stored state changes.
// `hash` identifies that content (used to cache message measurements).
struct CachedChatState { ChatNodeState state; size_t hash{0}; };
CachedChatState cachedState(const Canvas::NodeEntity& node);

} // namespace Chat
} // namespace Core
