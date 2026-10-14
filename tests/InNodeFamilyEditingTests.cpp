#include <cassert>
#include <iostream>
#include <QApplication>
#include "canvas/CanvasScene.h"
#include "canvas/NodeFactory.h"
#include "canvas/NodeLayout.h"
#include "canvas/ImageEditorLayout.h"
#include "canvas/CanvasTextDocument.h"
#include "canvas/CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"

void testGeminiChatEditorAndState() {
    {
        Canvas::CanvasScene inputScene;
        auto input = Canvas::NodeFactory::createImageInputNode(500, 0, 0);
        input->setContentText("Keep node content");
        inputScene.addEntity(input);
        Canvas::CanvasTextController inlineName;
        assert(inlineName.startEditing(inputScene, 500, "asset_name"));
        inlineName.selectAll();
        QKeyEvent rename(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, "Asset_Flat");
        inlineName.handleKeyPress(inputScene, &rename);
        inlineName.finishEditing(inputScene);
        assert(input->getAssetName() == "Asset_Flat");
        assert(input->getContentText() == "Keep node content");
    }
    std::cout << "[Test] testGeminiChatEditorAndState..." << std::endl;
    Canvas::CanvasScene scene;
    auto chatNode = Canvas::NodeFactory::createGeminiChatNode(42, 100.0f, 100.0f);
    assert(chatNode != nullptr);
    assert(chatNode->getBounds().width == 400.0f);
    assert(chatNode->getBounds().height == 640.0f);
    scene.addEntity(chatNode);

    // Verify text field geometry: only chat_input in composer at bottom
    auto fields = Canvas::NodeLayout::getTextFields(*chatNode);
    assert(fields.size() == 1);
    assert(fields[0].fieldKey == "chat_input");
    assert(fields[0].bounds.y() > 500.0f);
    assert(fields[0].bounds.height() < 100.0f);

    // Initial state
    auto state = Core::Chat::ChatNodeState::fromNode(*chatNode);
    assert(state.style == "general");
    assert(state.model == "flash");
    assert(state.messages.empty());
    assert(state.currentInput.empty());

    // Start in-node text editing on chat_input
    Canvas::CanvasTextController controller;
    bool started = controller.startEditing(scene, 42, "chat_input");
    assert(started);
    assert(controller.isActive());
    assert(controller.getActiveFieldKey() == "chat_input");

    // Type a prompt
    QKeyEvent keyH(QEvent::KeyPress, Qt::Key_H, Qt::NoModifier, "H");
    controller.handleKeyPress(scene, &keyH);
    QKeyEvent keyI(QEvent::KeyPress, Qt::Key_I, Qt::NoModifier, "i");
    controller.handleKeyPress(scene, &keyI);

    auto typingState = Core::Chat::ChatNodeState::fromNode(*chatNode);
    assert(typingState.currentInput == "Hi");

    // Press Enter without shift -> triggers submitRequested and finishes editing
    bool submitted = false;
    QObject::connect(&controller, &Canvas::CanvasTextController::submitRequested,
                     [&](Canvas::EntityId nid, const std::string &fkey) {
                         if (nid == 42 && fkey == "chat_input")
                             submitted = true;
                     });

    QKeyEvent enterKey(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    controller.handleKeyPress(scene, &enterKey);

    assert(submitted);
    assert(!controller.isActive());

    std::cout << "  -> PASSED" << std::endl;
}

void testTextProcessingNodesEditorAndState() {
    std::cout << "[Test] testTextProcessingNodesEditorAndState..." << std::endl;
    Canvas::CanvasScene scene;

    // 1. PromptProcessor node state & in-node editing
    auto procNode = Canvas::NodeFactory::createPromptProcessorNode(100, 0.0f, 0.0f);
    scene.addEntity(procNode);

    auto procState = Core::Text::PromptProcessorNodeState::fromNode(*procNode);
    assert(procState.safePrompt == true);
    assert(procState.technicalPrompt == false);
    assert(procState.model == "flash");

    // Random word generation
    std::string rndWord = Core::Text::PromptProcessorNodeState::getRandomWord("en");
    assert(!rndWord.empty());

    // Edit input prompt ("content")
    Canvas::CanvasTextController controller;
    bool editInOk = controller.startEditing(scene, 100, "content");
    assert(editInOk);
    QKeyEvent keyP(QEvent::KeyPress, Qt::Key_P, Qt::NoModifier, "Prompt");
    controller.handleKeyPress(scene, &keyP);
    controller.finishEditing(scene);

    auto stateAfterIn = Core::Text::PromptProcessorNodeState::fromNode(*procNode);
    assert(stateAfterIn.inputPrompt == "Prompt");

    // Edit enhanced result ("instructions")
    bool editOutOk = controller.startEditing(scene, 100, "instructions");
    assert(editOutOk);
    QKeyEvent keyE(QEvent::KeyPress, Qt::Key_E, Qt::NoModifier, "Enhanced");
    controller.handleKeyPress(scene, &keyE);
    controller.finishEditing(scene);

    auto stateAfterOut = Core::Text::PromptProcessorNodeState::fromNode(*procNode);
    assert(stateAfterOut.prompt == "Enhanced");
    assert(stateAfterOut.inputPrompt == "Prompt");

    // 2. Translator node state & language cycling
    auto transNode = Canvas::NodeFactory::createTranslatorNode(101, 0.0f, 0.0f);
    scene.addEntity(transNode);

    auto transState = Core::Text::TranslatorNodeState::fromNode(*transNode);
    assert(transState.targetLanguage == "ru");
    std::string nextLang = Core::Text::TranslatorNodeState::getNextLanguageCode("ru");
    assert(nextLang == "en");

    // Edit source text ("content")
    bool editSrcOk = controller.startEditing(scene, 101, "content");
    assert(editSrcOk);
    QKeyEvent keyS(QEvent::KeyPress, Qt::Key_S, Qt::NoModifier, "Source");
    controller.handleKeyPress(scene, &keyS);
    controller.finishEditing(scene);

    auto stateAfterSrc = Core::Text::TranslatorNodeState::fromNode(*transNode);
    assert(stateAfterSrc.inputText == "Source");

    // Edit translated text ("translated_text")
    bool editTransOk = controller.startEditing(scene, 101, "translated_text");
    assert(editTransOk);
    QKeyEvent keyT(QEvent::KeyPress, Qt::Key_T, Qt::NoModifier, "Translated");
    controller.handleKeyPress(scene, &keyT);
    controller.finishEditing(scene);

    auto stateAfterTrans = Core::Text::TranslatorNodeState::fromNode(*transNode);
    assert(stateAfterTrans.translatedText == "Translated");
    assert(stateAfterTrans.inputText == "Source");

    // 3. PromptSanitizer node state
    auto sanNode = Canvas::NodeFactory::createPromptSanitizerNode(102, 0.0f, 0.0f);
    scene.addEntity(sanNode);

    auto sanState = Core::Text::PromptSanitizerNodeState::fromNode(*sanNode);
    sanState.sanitizedPrompt = "Safe Artistic Prompt";
    sanState.saveToNode(*sanNode);

    auto loadedSanState = Core::Text::PromptSanitizerNodeState::fromNode(*sanNode);
    assert(loadedSanState.sanitizedPrompt == "Safe Artistic Prompt");

    // 4. PromptAnalyzer node state & 5-section editing
    auto analyzerNode = Canvas::NodeFactory::createPromptAnalyzerNode(103, 0.0f, 0.0f);
    scene.addEntity(analyzerNode);

    bool editEnvOk = controller.startEditing(scene, 103, "environment");
    assert(editEnvOk);
    QKeyEvent keyEnv(QEvent::KeyPress, Qt::Key_N, Qt::NoModifier, "Neon metropolis");
    controller.handleKeyPress(scene, &keyEnv);
    controller.finishEditing(scene);

    bool editCharOk = controller.startEditing(scene, 103, "characters");
    assert(editCharOk);
    QKeyEvent keyChar(QEvent::KeyPress, Qt::Key_C, Qt::NoModifier, "Android courier");
    controller.handleKeyPress(scene, &keyChar);
    controller.finishEditing(scene);

    bool editActOk = controller.startEditing(scene, 103, "action");
    assert(editActOk);
    QKeyEvent keyAct(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, "Delivering encrypted drive");
    controller.handleKeyPress(scene, &keyAct);
    controller.finishEditing(scene);

    bool editEmoOk = controller.startEditing(scene, 103, "emotion");
    assert(editEmoOk);
    QKeyEvent keyEmo(QEvent::KeyPress, Qt::Key_E, Qt::NoModifier, "Urgent, gritty");
    controller.handleKeyPress(scene, &keyEmo);
    controller.finishEditing(scene);

    bool editStyOk = controller.startEditing(scene, 103, "style");
    assert(editStyOk);
    QKeyEvent keySty(QEvent::KeyPress, Qt::Key_S, Qt::NoModifier, "Cyberpunk 2077 cinematic");
    controller.handleKeyPress(scene, &keySty);
    controller.finishEditing(scene);

    auto analyzerState = Core::Text::PromptAnalyzerNodeState::fromNode(*analyzerNode);
    assert(analyzerState.environment == "Neon metropolis");
    assert(analyzerState.characters.size() == 1 && analyzerState.characters[0] == "Android courier");
    assert(analyzerState.action == "Delivering encrypted drive");
    assert(analyzerState.emotion == "Urgent, gritty");
    assert(analyzerState.style == "Cyberpunk 2077 cinematic");
    std::string comb = analyzerState.getCombinedPrompt();
    assert(comb.find("Neon metropolis") != std::string::npos);
    assert(comb.find("Android courier") != std::string::npos);

    // 5. ImageAnalyzer node state & editing
    auto imgAnalyzerNode = Canvas::NodeFactory::createImageAnalyzerNode(104, 0.0f, 0.0f);
    scene.addEntity(imgAnalyzerNode);

    bool editImgDescOk = controller.startEditing(scene, 104, "content");
    assert(editImgDescOk);
    QKeyEvent keyDesc(QEvent::KeyPress, Qt::Key_D, Qt::NoModifier, "High-tech hovering drone");
    controller.handleKeyPress(scene, &keyDesc);
    controller.finishEditing(scene);

    auto imgAnalyzerState = Core::Text::ImageAnalyzerNodeState::fromNode(*imgAnalyzerNode);
    assert(imgAnalyzerState.description == "High-tech hovering drone");

    // 6. DataReader node state & editing
    auto dataReaderNode = Canvas::NodeFactory::createDataReaderNode(105, 0.0f, 0.0f);
    scene.addEntity(dataReaderNode);

    bool editDataTextOk = controller.startEditing(scene, 105, "content");
    assert(editDataTextOk);
    QKeyEvent keyData(QEvent::KeyPress, Qt::Key_D, Qt::NoModifier, "Dataset prompt annotations");
    controller.handleKeyPress(scene, &keyData);
    controller.finishEditing(scene);

    auto dataReaderState = Core::Text::DataReaderNodeState::fromNode(*dataReaderNode);
    assert(dataReaderState.text == "Dataset prompt annotations");

    // 7. Note node state & editing
    auto noteNode = Canvas::NodeFactory::createNoteNode(106, 0.0f, 0.0f);
    scene.addEntity(noteNode);

    bool editNoteOk = controller.startEditing(scene, 106, "content");
    assert(editNoteOk);
    controller.selectAll();
    QKeyEvent keyNote(QEvent::KeyPress, Qt::Key_N, Qt::NoModifier, "Remember to increase CFG scale");
    controller.handleKeyPress(scene, &keyNote);
    controller.finishEditing(scene);

    auto noteState = Core::Text::NoteNodeState::fromNode(*noteNode);
    assert(noteState.text == "Remember to increase CFG scale");

    std::cout << "  -> PASSED" << std::endl;
}

void testSequenceNodesEditorAndState() {
    std::cout << "[Test] testSequenceNodesEditorAndState..." << std::endl;
    Canvas::CanvasScene scene;
    Canvas::CanvasTextController controller;

    // 1. PromptSequenceEditor
    auto seqNode = Canvas::NodeFactory::createPromptSequenceEditorNode(201, 0.0f, 0.0f);
    scene.addEntity(seqNode);

    // Edit instructions
    bool editSeqInstrOk = controller.startEditing(scene, 201, "instructions");
    assert(editSeqInstrOk);
    controller.selectAll();
    QKeyEvent keySeqInstr(QEvent::KeyPress, Qt::Key_I, Qt::NoModifier,
                          "Color grade with vivid cyberpunk neon");
    controller.handleKeyPress(scene, &keySeqInstr);
    controller.finishEditing(scene);

    auto seqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*seqNode);
    assert(seqState.instruction == "Color grade with vivid cyberpunk neon");

    // Edit selected scene prompt (default scene index 0)
    bool editSeqPromptOk = controller.startEditing(scene, 201, "content");
    assert(editSeqPromptOk);
    controller.selectAll();
    QKeyEvent keySeqPrompt(QEvent::KeyPress, Qt::Key_P, Qt::NoModifier,
                           "Close up on cybernetic eye reflection");
    controller.handleKeyPress(scene, &keySeqPrompt);
    controller.finishEditing(scene);

    seqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*seqNode);
    assert(!seqState.sourcePrompts.empty());
    assert(seqState.sourcePrompts[0].prompt == "Close up on cybernetic eye reflection");

    // Switch selected scene to index 1 and edit prompt
    seqState.selectedFrameIndex = 1;
    seqState.saveToNode(*seqNode);

    bool editSeqPrompt2Ok = controller.startEditing(scene, 201, "content");
    assert(editSeqPrompt2Ok);
    controller.selectAll();
    QKeyEvent keySeqPrompt2(QEvent::KeyPress, Qt::Key_P, Qt::NoModifier,
                            "Wide aerial drone shot over the glowing mega-city");
    controller.handleKeyPress(scene, &keySeqPrompt2);
    controller.finishEditing(scene);

    seqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*seqNode);
    assert(seqState.sourcePrompts.size() >= 2);
    assert(seqState.sourcePrompts[1].prompt == "Wide aerial drone shot over the glowing mega-city");

    // 2. ImageSequenceGenerator
    auto imgSeqNode = Canvas::NodeFactory::createImageSequenceGeneratorNode(202, 0.0f, 0.0f);
    scene.addEntity(imgSeqNode);

    // Edit selected frame prompt (default frame index 0)
    bool editImgSeqPromptOk = controller.startEditing(scene, 202, "content");
    assert(editImgSeqPromptOk);
    controller.selectAll();
    QKeyEvent keyImgSeqPrompt(QEvent::KeyPress, Qt::Key_F, Qt::NoModifier,
                              "Cinematic shot of hero standing in the rain");
    controller.handleKeyPress(scene, &keyImgSeqPrompt);
    controller.finishEditing(scene);

    auto imgSeqState = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*imgSeqNode);
    assert(!imgSeqState.frames.empty());
    assert(imgSeqState.frames[0].prompt == "Cinematic shot of hero standing in the rain");

    // Switch selected frame to index 1 and edit prompt
    imgSeqState.selectedFrameIndex = 1;
    imgSeqState.saveToNode(*imgSeqNode);

    bool editImgSeqPrompt2Ok = controller.startEditing(scene, 202, "content");
    assert(editImgSeqPrompt2Ok);
    controller.selectAll();
    QKeyEvent keyImgSeqPrompt2(QEvent::KeyPress, Qt::Key_F, Qt::NoModifier,
                               "Dramatic close-up on neon reflection");
    controller.handleKeyPress(scene, &keyImgSeqPrompt2);
    controller.finishEditing(scene);

    imgSeqState = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*imgSeqNode);
    assert(imgSeqState.frames.size() >= 2);
    assert(imgSeqState.frames[1].prompt == "Dramatic close-up on neon reflection");

    std::cout << "  -> PASSED" << std::endl;
}
