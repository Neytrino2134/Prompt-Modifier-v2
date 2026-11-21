#include "ImageContractSupport.h"
#include "services/ModelCatalog.h"

void ChatStateContracts(QTemporaryDir &dir, QImage &image, const QString &path, QString &error, Canvas::CanvasCamera &camera) {
    // === Gemini Chat Node Parity & State Contract Tests ===
    // 1. Persona lookup & prompt extraction
    const auto &personas = Core::Chat::ChatPersona::getAvailablePersonas();
    check(personas.size() >= 6, "All 6 chat personas must be defined");
    const auto *promptPers = Core::Chat::ChatPersona::findPersona("prompt");
    check(promptPers != nullptr && promptPers->label == "Prompt", "Prompt persona lookup failed");
    check(promptPers->systemPrompt.find("Expert Image Prompt Engineer") != std::string::npos,
          "Prompt persona instruction mismatch");

    std::string rawReply = "Sure! Here is your Midjourney prompt:\n```prompt\nA majestic cyberpunk dragon "
                           "with neon wings in rainfall, 8k hyperdetailed\n```\nHope you like it!";
    std::string extractedPrompt = Core::Chat::ChatNodeState::extractPromptBlock(rawReply);
    check(extractedPrompt == "A majestic cyberpunk dragon with neon wings in rainfall, 8k hyperdetailed",
          "Prompt block extraction failed");

    // 2. ChatNodeState serialization & round-trip
    Core::Chat::ChatNodeState chatState;
    chatState.style = "prompt";
    chatState.model = "pro";
    chatState.useSearch = true;
    chatState.currentInput = "Generate an anime hero";

    Core::Chat::ChatAttachment att1;
    att1.name = "pose.png";
    att1.type = "image/png";
    att1.data = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUg==";
    chatState.attachments.push_back(att1);

    Core::Chat::ChatMessage userMsg;
    userMsg.role = "user";
    userMsg.content = "Create prompt for this character";
    userMsg.images.push_back(att1.data);
    chatState.messages.push_back(userMsg);

    Core::Chat::ChatMessage assistantMsg;
    assistantMsg.role = "model";
    assistantMsg.content = rawReply;
    assistantMsg.groundingSources.push_back("https://example.com/source");
    chatState.messages.push_back(assistantMsg);
    chatState.lastPrompt = extractedPrompt;

    std::string serializedJson = chatState.toJsonString(true);
    Core::Chat::ChatNodeState roundTripState = Core::Chat::ChatNodeState::fromJsonString(serializedJson);
    check(roundTripState.style == "prompt", "Chat style lost in round-trip");
    check(roundTripState.model == "pro", "Chat model lost in round-trip");
    check(roundTripState.useSearch == true, "Chat useSearch lost in round-trip");
    check(roundTripState.currentInput == "Generate an anime hero", "Chat currentInput lost in round-trip");
    check(roundTripState.attachments.size() == 1 && roundTripState.attachments[0].name == "pose.png",
          "Chat attachments lost");
    check(roundTripState.messages.size() == 2, "Chat messages count lost");
    check(roundTripState.messages[1].groundingSources.size() == 1, "Chat grounding sources lost");
    check(roundTripState.lastPrompt == extractedPrompt, "Chat lastPrompt lost");
    // "pro" / "flash" follow the models chosen in the app settings (Google or OpenAI); explicit ids are kept.
    check(roundTripState.getResolvedModelName() == Services::Models::textSelected(true).toStdString(),
          "Pro model resolution incorrect");
    {
        Core::Chat::ChatNodeState explicitModel;
        explicitModel.model = "gpt-6-luna";
        check(explicitModel.getResolvedModelName() == "gpt-6-luna" && explicitModel.usesOpenAi(),
              "Explicit OpenAI model not kept");
        explicitModel.messages.push_back({"user", "hi", {}, {}, {}});
        explicitModel.messages.push_back({"model", "hello", {}, {}, "gpt-6-luna"});
        const auto openAiPayload = Services::GeminiChatService::instance().buildOpenAiPayload(explicitModel, "gpt-6-luna");
        check(openAiPayload["input"].toArray().size() == 2 &&
                  openAiPayload["input"].toArray()[1].toObject()["role"].toString() == "assistant",
              "OpenAI payload must map model turns to assistant");
    }

    // 3. GeminiChatService payload construction & response parsing
    auto chatPayload = Services::GeminiChatService::instance().buildChatPayload(chatState);
    check(chatPayload.contains("systemInstruction"), "Chat payload missing systemInstruction");
    check(chatPayload.contains("tools") && chatPayload["tools"].toArray().size() == 1,
          "Chat payload missing googleSearch tool");
    auto contentTurns = chatPayload["contents"].toArray();
    check(contentTurns.size() == 2, "Chat payload contents turn count mismatch");
    check(contentTurns[0].toObject()["role"].toString() == "user", "User turn role mismatch");
    check(contentTurns[1].toObject()["role"].toString() == "model", "Model turn role mismatch");

    // Test response parsing
    QJsonObject mockResponse;
    QJsonArray mockCandidates;
    QJsonObject candidateObj;
    QJsonObject contentObj;
    QJsonArray partsArr;
    QJsonObject textPart;
    textPart["text"] = QString::fromStdString(
        "Here is another prompt:\n```prompt\nFuturistic city skyline at sunset\n```\n");
    partsArr.append(textPart);
    contentObj["parts"] = partsArr;
    candidateObj["content"] = contentObj;
    QJsonObject mockGMeta;
    QJsonArray gChunks;
    QJsonObject chunkObj;
    QJsonObject webObj;
    webObj["uri"] = "https://gemini.google.com";
    chunkObj["web"] = webObj;
    gChunks.append(chunkObj);
    mockGMeta["groundingChunks"] = gChunks;
    candidateObj["groundingMetadata"] = mockGMeta;
    mockCandidates.append(candidateObj);
    mockResponse["candidates"] = mockCandidates;

    Core::Chat::ChatNodeState testParseState;
    QString chatParseErr;
    bool parseOk = Services::GeminiChatService::instance().parseChatResponse(mockResponse, testParseState,
                                                                             &chatParseErr);
    check(parseOk && chatParseErr.isEmpty(), "Failed to parse mock Gemini chat response");
    check(testParseState.messages.size() == 1, "Response candidate not appended to messages");
    check(testParseState.lastPrompt == "Futuristic city skyline at sunset",
          "Extracted prompt not set from candidate");
    check(testParseState.messages[0].groundingSources.size() == 1 &&
              testParseState.messages[0].groundingSources[0] == "https://gemini.google.com",
          "Grounding source not parsed");

    // 4. NodeFactory & Layout Contract for GeminiChat
    auto chatNode = Canvas::NodeFactory::createGeminiChatNode(50, 100.0f, 200.0f);
    check(chatNode != nullptr, "NodeFactory::createGeminiChatNode returned null");
    check(chatNode->getBounds().width == 400.0f && chatNode->getBounds().height == 640.0f,
          "GeminiChat dimensions must be 400x640");
    check(std::abs(chatNode->getHeaderColor().y - 0.725f) < 0.05f,
          "GeminiChat header color must be emerald green");
    check(chatNode->findPort("in_query") != nullptr, "GeminiChat missing in_query port");
    check(chatNode->findPort("in_context_image") != nullptr, "GeminiChat missing in_context_image port");
    check(chatNode->findPort("out_response") != nullptr, "GeminiChat missing out_response port");

    auto chatFields = Canvas::NodeLayout::getTextFields(*chatNode);
    check(chatFields.size() == 1 && chatFields[0].fieldKey == "chat_input",
          "GeminiChat layout field must be chat_input");
    check(chatFields[0].bounds.y() > 500.0f && chatFields[0].bounds.height() < 100.0f,
          "chat_input must be located inside the composer, not covering node card");

    // 5. Scene serialization with GeminiChat
    Canvas::CanvasScene chatScene;
    chatState.saveToNode(*chatNode);
    chatScene.addEntity(chatNode);
    auto chatData = Serialization::SceneSerializer::serializeToByteArray(chatScene, camera);
    Canvas::CanvasScene loadedChatScene;
    Canvas::CanvasCamera loadedChatCamera;
    bool loadedOk =
        Serialization::SceneSerializer::deserializeFromByteArray(chatData, loadedChatScene, loadedChatCamera);
    check(loadedOk, "Deserialization of GeminiChat scene failed");
    auto loadedChatNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedChatScene.getEntity(50));
    check(loadedChatNode != nullptr, "Loaded GeminiChat node not found");
    auto loadedState = Core::Chat::ChatNodeState::fromNode(*loadedChatNode);
    check(loadedState.style == "prompt" && loadedState.messages.size() == 2,
          "GeminiChat state not preserved across scene serialization");
}
