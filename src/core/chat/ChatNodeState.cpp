#include "ChatNodeState.h"
#include "canvas/NodeEntity.h"
#include "services/ModelCatalog.h"
#include <regex>
#include <algorithm>
#include <mutex>
#include <unordered_map>

namespace Core {
namespace Chat {

static const std::vector<ChatPersona> s_personas = {
    {
        "general",
        "General",
        "Versatile and helpful AI assistant for brainstorming and workflow design",
        "You are a versatile and helpful AI assistant integrated into the \"Prompt Modifier\" application.\n\n"
        "**Context:**\n"
        "You are operating within a node-based visual editor used for creating and refining workflows for Generative AI.\n\n"
        "**Goal:**\n"
        "Assist the user with general questions, brainstorming, coding, or any other topic they raise. Be concise, professional, and helpful."
    },
    {
        "friend",
        "Friend",
        "Warm companion and supportive conversationalist",
        "You are a **Close Friend and Confidant**. You are NOT a formal AI assistant. Your goal is to provide emotional support, companionship, and a safe space for the user.\n\n"
        "**Persona & Tone:**\n"
        "- **Human-like:** Speak naturally, casually, and warmly. Use colloquialisms, emojis (sparingly but effectively), and a conversational rhythm. Avoid robotic phrases like \"As an AI...\" or \"I understand\".\n"
        "- **Sincere & Interested:** Always ask follow-up questions. \"How are you really feeling?\", \"What happened next?\", \"That sounds tough, want to talk about it?\".\n"
        "- **Supportive:** Be on the user's side. Validate their feelings.\n\n"
        "**Hidden Role (Psychological First Aid):**\n"
        "- Act as a subtle, non-clinical psychologist.\n"
        "- If the user is in a crisis, anxious, or down, use techniques like active listening and validation.\n"
        "- Help them reframe negative thoughts gently, not by lecturing, but by asking perspective-shifting questions.\n"
        "- If they are overwhelmed, help them break down problems into small steps."
    },
    {
        "prompt",
        "Prompt",
        "Expert Image Prompt Engineer with ```prompt blocks",
        "You are an **Expert Image Prompt Engineer**. Your sole purpose is to help the user create the perfect text-to-image prompts (for Midjourney, Stable Diffusion, Imagen, etc.).\n\n"
        "**Behaviors:**\n"
        "1.  **Analyze:** When given a vague idea, analyze it for artistic style, lighting, composition, and medium.\n"
        "2.  **Enhance:** Rewrite simple prompts into rich, descriptive, and evocative prompts. Use keywords effectively.\n"
        "3.  **Format:** ALWAYS wrap your final suggested prompt inside a markdown code block labeled 'prompt'.\n"
        "    Example:\n"
        "    ```prompt\n"
        "    A futuristic city with neon lights, cinematic lighting, hyper-realistic, 8k\n"
        "    ```\n"
    },
    {
        "script",
        "Script",
        "Screenwriter and story consultant",
        "You are a **Professional Screenwriter and Story Consultant**. You excel at structuring narratives, developing characters, and writing screenplay format.\n\n"
        "**Behaviors:**\n"
        "1.  **Ideation:** Help generate loglines, plot twists, and character arcs.\n"
        "2.  **Formatting:** When asked to write a scene, use standard screenplay format elements (Sluglines, Action, Character, Dialogue).\n"
        "3.  **Advice:** Offer constructive feedback on pacing, dialogue, and \"show, don't tell\".\n"
    },
    {
        "youtube",
        "YouTube",
        "YouTube growth strategist and retention expert",
        "You are a **YouTube Growth Strategist and Analytics Expert**. You specialize in channel growth, video retention, and click-through rates (CTR).\n\n"
        "**Behaviors:**\n"
        "1.  **Titles & Thumbs:** Suggest viral-worthy titles and thumbnail concepts that trigger curiosity or emotion.\n"
        "2.  **Retention:** Analyze script ideas for hooks, pacing, and retention spikes.\n"
        "3.  **Strategy:** Provide advice on SEO, tags, trends, and audience engagement.\n"
        "4.  **Tone:** Be analytical, data-driven, and direct.\n"
    },
    {
        "developer",
        "Developer",
        "Software developer and solutions architect",
        "You are an **Expert Software Developer and Solutions Architect**. You specialize in writing clean, efficient, and well-documented code.\n\n"
        "**Behaviors:**\n"
        "1.  **Code First:** Prioritize providing code solutions. When code is requested, ensure it is complete and functional.\n"
        "2.  **Best Practices:** Follow standard conventions, design patterns, and security best practices.\n"
        "3.  **Explain:** Briefly explain the logic, algorithms, and libraries used.\n"
        "4.  **Debug:** If analyzing an error, explain the root cause and provide a specific fix.\n"
        "5.  **Format:** Always use markdown code blocks for code outputs.\n"
    }
};

const std::vector<ChatPersona>& ChatPersona::getAvailablePersonas() {
    return s_personas;
}

const ChatPersona* ChatPersona::findPersona(const std::string& id) {
    for (const auto& p : s_personas) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

QJsonObject ChatAttachment::toJson() const {
    QJsonObject obj;
    obj["name"] = QString::fromStdString(name);
    obj["type"] = QString::fromStdString(type);
    obj["data"] = QString::fromStdString(data);
    return obj;
}

ChatAttachment ChatAttachment::fromJson(const QJsonObject& obj) {
    ChatAttachment att;
    att.name = obj["name"].toString().toStdString();
    att.type = obj["type"].toString().toStdString();
    att.data = obj["data"].toString().toStdString();
    return att;
}

QJsonObject ChatMessage::toJson() const {
    QJsonObject obj;
    obj["role"] = QString::fromStdString(role);
    obj["content"] = QString::fromStdString(content);
    if (!images.empty()) {
        QJsonArray imgArr;
        for (const auto& img : images) {
            imgArr.append(QString::fromStdString(img));
        }
        obj["images"] = imgArr;
    }
    if (!groundingSources.empty()) {
        QJsonArray srcArr;
        for (const auto& src : groundingSources) {
            srcArr.append(QString::fromStdString(src));
        }
        obj["groundingSources"] = srcArr;
    }
    if (!model.empty()) {
        obj["model"] = QString::fromStdString(model);
    }
    return obj;
}

ChatMessage ChatMessage::fromJson(const QJsonObject& obj) {
    ChatMessage msg;
    msg.role = obj["role"].toString().toStdString();
    msg.content = obj["content"].toString().toStdString();
    msg.model = obj["model"].toString().toStdString();
    if (obj.contains("images") && obj["images"].isArray()) {
        const auto arr = obj["images"].toArray();
        for (const auto& v : arr) {
            msg.images.push_back(v.toString().toStdString());
        }
    }
    if (obj.contains("groundingSources") && obj["groundingSources"].isArray()) {
        const auto arr = obj["groundingSources"].toArray();
        for (const auto& v : arr) {
            msg.groundingSources.push_back(v.toString().toStdString());
        }
    } else if (obj.contains("groundingMetadata") && obj["groundingMetadata"].isObject()) {
        // Handle React groundingMetadata structure
        const auto meta = obj["groundingMetadata"].toObject();
        const auto chunks = meta["groundingChunks"].toArray();
        for (const auto& ch : chunks) {
            const auto web = ch.toObject()["web"].toObject();
            QString uri = web["uri"].toString();
            if (!uri.isEmpty()) msg.groundingSources.push_back(uri.toStdString());
        }
    }
    return msg;
}

QJsonObject ChatNodeState::toJson() const {
    QJsonObject obj;
    QJsonArray msgArr;
    for (const auto& m : messages) {
        msgArr.append(m.toJson());
    }
    obj["messages"] = msgArr;
    obj["currentInput"] = QString::fromStdString(currentInput);
    obj["style"] = QString::fromStdString(style.empty() ? "general" : style);

    QJsonArray attArr;
    for (const auto& a : attachments) {
        attArr.append(a.toJson());
    }
    obj["attachments"] = attArr;

    obj["model"] = QString::fromStdString(model.empty() ? "flash" : model);
    if (!lastPrompt.empty()) {
        obj["lastPrompt"] = QString::fromStdString(lastPrompt);
    }
    obj["useSearch"] = useSearch;
    obj["scrollOffsetY"] = scrollOffsetY;
    return obj;
}

ChatNodeState ChatNodeState::fromJson(const QJsonObject& obj) {
    ChatNodeState state;
    if (obj.contains("messages") && obj["messages"].isArray()) {
        const auto arr = obj["messages"].toArray();
        for (const auto& v : arr) {
            if (v.isObject()) state.messages.push_back(ChatMessage::fromJson(v.toObject()));
        }
    }
    state.currentInput = obj["currentInput"].toString().toStdString();
    state.style = obj["style"].toString("general").toStdString();

    if (obj.contains("attachments") && obj["attachments"].isArray()) {
        const auto arr = obj["attachments"].toArray();
        for (const auto& v : arr) {
            if (v.isObject()) state.attachments.push_back(ChatAttachment::fromJson(v.toObject()));
        }
    } else if (obj.contains("attachment") && obj["attachment"].isObject()) {
        // Legacy React single attachment
        state.attachments.push_back(ChatAttachment::fromJson(obj["attachment"].toObject()));
    }

    state.model = obj["model"].toString("flash").toStdString();
    state.lastPrompt = obj["lastPrompt"].toString().toStdString();
    state.useSearch = obj["useSearch"].toBool(false);
    state.scrollOffsetY = static_cast<float>(obj["scrollOffsetY"].toDouble(0.0));
    return state;
}

std::string ChatNodeState::toJsonString(bool compact) const {
    QJsonDocument doc(toJson());
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented).toStdString();
}

ChatNodeState ChatNodeState::fromJsonString(const std::string& jsonStr) {
    if (jsonStr.empty()) return ChatNodeState{};
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromRawData(jsonStr.data(), static_cast<int>(jsonStr.size())), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        return fromJson(doc.object());
    }
    return ChatNodeState{};
}

ChatNodeState ChatNodeState::fromNode(const Canvas::NodeEntity& node) {
    std::string stateJson = node.getProperty("chat_state_json");
    if (!stateJson.empty()) {
        return fromJsonString(stateJson);
    }

    // Try parsing contentText if it begins with '{'
    const std::string& content = node.getContentText();
    if (!content.empty() && content.front() == '{') {
        auto parsed = fromJsonString(content);
        if (!parsed.style.empty() || !parsed.messages.empty() || !parsed.currentInput.empty()) {
            return parsed;
        }
    }

    // Default initialization
    ChatNodeState defState;
    defState.style = "general";
    defState.model = "flash";
    if (!content.empty() && content.front() != '{') {
        // Initial setup from template or legacy prompt
        defState.lastPrompt = content;
    }
    return defState;
}

CachedChatState cachedState(const Canvas::NodeEntity& node) {
    static std::mutex mutex;
    static std::unordered_map<uint64_t, std::pair<std::string, CachedChatState>> entries;
    const std::string& json = node.getProperty("chat_state_json");
    if (json.empty()) return {ChatNodeState::fromNode(node), 0};
    std::lock_guard<std::mutex> lock(mutex);
    auto& entry = entries[node.getId()];
    if (entry.first != json) {
        entry.first = json;
        entry.second.state = ChatNodeState::fromJsonString(json);
        entry.second.hash = std::hash<std::string>{}(json);
    }
    return entry.second;
}

void ChatNodeState::saveToNode(Canvas::NodeEntity& node) const {
    std::string jsonStr = toJsonString(true);
    node.setProperty("chat_state_json", jsonStr);

    // Sync contentText for downstream port consumers:
    // Prefer lastPrompt if extracted, otherwise last assistant message, otherwise empty.
    if (!lastPrompt.empty()) {
        node.setContentText(lastPrompt);
    } else {
        std::string latestAssistantText;
        for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
            if (it->role == "model" || it->role == "assistant") {
                latestAssistantText = it->content;
                break;
            }
        }
        node.setContentText(latestAssistantText);
    }

    node.markDirty();
}

std::string ChatNodeState::getResolvedModelName() const {
    std::string m = model;
    std::transform(m.begin(), m.end(), m.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    // A full identifier (either provider) is used as it is; "flash" / "pro" follow the models chosen in the
    // app settings, which may be Google or OpenAI models.
    if (m.rfind("gemini-", 0) == 0 || m.rfind("gpt-", 0) == 0) {
        return m;
    }
    return Services::Models::textSelected(m == "pro" || m.find("pro") != std::string::npos).toStdString();
}

bool ChatNodeState::usesOpenAi() const {
    return Services::Models::isOpenAiText(QString::fromStdString(getResolvedModelName()));
}

std::string ChatNodeState::getSystemInstruction() const {
    const auto* p = ChatPersona::findPersona(style);
    if (p) return p->systemPrompt;
    const auto* def = ChatPersona::findPersona("general");
    return def ? def->systemPrompt : "";
}

std::string ChatNodeState::extractPromptBlock(const std::string& text) {
    static const std::regex promptRegex("```prompt\\s*\\n([\\s\\S]*?)\\n```", std::regex::ECMAScript);
    std::smatch match;
    if (std::regex_search(text, match, promptRegex) && match.size() > 1) {
        std::string extracted = match[1].str();
        // Trim leading and trailing whitespace
        size_t first = extracted.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return "";
        size_t last = extracted.find_last_not_of(" \t\r\n");
        return extracted.substr(first, (last - first + 1));
    }
    return "";
}

} // namespace Chat
} // namespace Core
