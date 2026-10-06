#include "ImageContractSupport.h"

void TextStateContracts(QTemporaryDir& dir, QImage& image, const QString& path, QString& error) {
        // 6. Milestone R04 / R05 Contracts: PromptProcessor, Translator, PromptSanitizer
        // PromptProcessor contract
        auto procNode = Canvas::NodeFactory::createPromptProcessorNode(60, 200.0f, 200.0f);
        check(procNode != nullptr, "createPromptProcessorNode returned null");
        check(procNode->getBounds().width == 360.0f && procNode->getBounds().height == 400.0f, "PromptProcessor dimensions must be 360x400");
        check(std::abs(procNode->getHeaderColor().x - 0.388f) < 0.05f, "PromptProcessor header color must be indigo");
        check(procNode->findPort("in_prompt") != nullptr, "PromptProcessor missing in_prompt");
        check(procNode->findPort("out_prompt") != nullptr, "PromptProcessor missing out_prompt");

        Core::Text::PromptProcessorNodeState procState;
        procState.inputPrompt = "Cyberpunk street in rain";
        procState.prompt = "Cyberpunk street in neon rain, raytraced reflections, cinematic lighting";
        procState.safePrompt = true;
        procState.technicalPrompt = true;
        procState.model = "pro";
        procState.saveToNode(*procNode);

        auto parsedProcState = Core::Text::PromptProcessorNodeState::fromNode(*procNode);
        check(parsedProcState.inputPrompt == "Cyberpunk street in rain", "PromptProcessor inputPrompt not preserved");
        check(parsedProcState.prompt == "Cyberpunk street in neon rain, raytraced reflections, cinematic lighting", "PromptProcessor prompt not preserved");
        check(parsedProcState.technicalPrompt == true, "PromptProcessor technicalPrompt flag not preserved");
        check(parsedProcState.model == "pro", "PromptProcessor model not preserved");

        // Translator contract
        auto transNode = Canvas::NodeFactory::createTranslatorNode(61, 300.0f, 300.0f);
        check(transNode != nullptr, "createTranslatorNode returned null");
        check(transNode->getBounds().width == 340.0f && transNode->getBounds().height == 380.0f, "Translator dimensions must be 340x380");
        check(std::abs(transNode->getHeaderColor().z - 0.922f) < 0.05f, "Translator header color must be blue");
        check(transNode->findPort("in_source") != nullptr, "Translator missing in_source");
        check(transNode->findPort("out_translated") != nullptr, "Translator missing out_translated");

        Core::Text::TranslatorNodeState transState;
        transState.inputText = "Космический корабль";
        transState.targetLanguage = "en";
        transState.translatedText = "Spaceship drifting in deep space";
        transState.model = "flash";
        transState.saveToNode(*transNode);

        auto parsedTransState = Core::Text::TranslatorNodeState::fromNode(*transNode);
        check(parsedTransState.inputText == "Космический корабль", "Translator inputText not preserved");
        check(parsedTransState.targetLanguage == "en", "Translator targetLanguage not preserved");
        check(parsedTransState.translatedText == "Spaceship drifting in deep space", "Translator translatedText not preserved");

        // PromptSanitizer contract
        auto sanNode = Canvas::NodeFactory::createPromptSanitizerNode(62, 400.0f, 400.0f);
        check(sanNode != nullptr, "createPromptSanitizerNode returned null");
        check(sanNode->getBounds().width == 300.0f && sanNode->getBounds().height == 220.0f, "PromptSanitizer dimensions must be 300x220");
        check(std::abs(sanNode->getHeaderColor().y - 0.569f) < 0.05f, "PromptSanitizer header color must be cyan");
        check(sanNode->findPort("in_prompt") != nullptr, "PromptSanitizer missing in_prompt");
        check(sanNode->findPort("out_sanitized") != nullptr, "PromptSanitizer missing out_sanitized");

        Core::Text::PromptSanitizerNodeState sanState;
        sanState.sanitizedPrompt = "A serene forest path";
        sanState.saveToNode(*sanNode);

        auto parsedSanState = Core::Text::PromptSanitizerNodeState::fromNode(*sanNode);
        check(parsedSanState.sanitizedPrompt == "A serene forest path", "PromptSanitizer sanitizedPrompt not preserved");

        // Scene round-trip with all text nodes
        Canvas::CanvasScene textScene;
        textScene.addEntity(procNode);
        textScene.addEntity(transNode);
        textScene.addEntity(sanNode);

        auto textData = Serialization::SceneSerializer::serializeToByteArray(textScene, camera);
        Canvas::CanvasScene loadedTextScene;
        Canvas::CanvasCamera loadedTextCamera;
        bool loadedTextOk = Serialization::SceneSerializer::deserializeFromByteArray(textData, loadedTextScene, loadedTextCamera);
        check(loadedTextOk, "Deserialization of text processing scene failed");
        auto loadedProc = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedTextScene.getEntity(60));
        auto loadedTrans = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedTextScene.getEntity(61));
        auto loadedSan = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedTextScene.getEntity(62));
        check(loadedProc && loadedTrans && loadedSan, "Not all text nodes restored from scene");
        check(Core::Text::PromptProcessorNodeState::fromNode(*loadedProc).technicalPrompt == true, "PromptProcessor state not restored from scene");
        check(Core::Text::TranslatorNodeState::fromNode(*loadedTrans).targetLanguage == "en", "Translator state not restored from scene");
        check(Core::Text::PromptSanitizerNodeState::fromNode(*loadedSan).sanitizedPrompt == "A serene forest path", "PromptSanitizer state not restored from scene");


}
