#include "ImageContractSupport.h"

void AnalysisStateContracts(QTemporaryDir& dir, QImage& image, const QString& path, QString& error) {
        // 7. Milestone R04 (Pt. 2) & R05 Contracts: PromptAnalyzer, ImageAnalyzer, DataReader, Note, RerouteDot
        // PromptAnalyzer contract
        auto analyzerNode = Canvas::NodeFactory::createPromptAnalyzerNode(70, 500.0f, 500.0f);
        check(analyzerNode != nullptr, "createPromptAnalyzerNode returned null");
        check(analyzerNode->getBounds().width == 360.0f && analyzerNode->getBounds().height == 540.0f, "PromptAnalyzer dimensions must be 360x540");
        check(std::abs(analyzerNode->getHeaderColor().x - 0.549f) < 0.05f, "PromptAnalyzer header color must be violet");
        check(analyzerNode->findPort("in_prompt") != nullptr, "PromptAnalyzer missing in_prompt");
        check(analyzerNode->findPort("out_optimized") != nullptr, "PromptAnalyzer missing out_optimized");
        check(analyzerNode->findPort("out_environment") != nullptr, "PromptAnalyzer missing out_environment");
        check(analyzerNode->findPort("out_characters") != nullptr, "PromptAnalyzer missing out_characters");
        check(analyzerNode->findPort("out_action") != nullptr, "PromptAnalyzer missing out_action");
        check(analyzerNode->findPort("out_emotion") != nullptr, "PromptAnalyzer missing out_emotion");
        check(analyzerNode->findPort("out_style") != nullptr, "PromptAnalyzer missing out_style");

        Core::Text::PromptAnalyzerNodeState analyzerState;
        analyzerState.environment = "A moody rain-soaked alley in Neo-Tokyo";
        analyzerState.characters = {"A detective in a dark trench coat with a cybernetic glowing eye"};
        analyzerState.action = "Smoking a cigarette under flickering neon light";
        analyzerState.emotion = "Melancholy, mysterious, isolated";
        analyzerState.style = "Cinematic film noir, 35mm lens, anamorphic flare";
        analyzerState.softPrompt = true;
        analyzerState.saveToNode(*analyzerNode);

        auto parsedAnalyzerState = Core::Text::PromptAnalyzerNodeState::fromNode(*analyzerNode);
        check(parsedAnalyzerState.environment == "A moody rain-soaked alley in Neo-Tokyo", "PromptAnalyzer environment not preserved");
        check(parsedAnalyzerState.characters.size() == 1 && parsedAnalyzerState.characters[0] == "A detective in a dark trench coat with a cybernetic glowing eye", "PromptAnalyzer characters not preserved");
        check(parsedAnalyzerState.action == "Smoking a cigarette under flickering neon light", "PromptAnalyzer action not preserved");
        check(parsedAnalyzerState.emotion == "Melancholy, mysterious, isolated", "PromptAnalyzer emotion not preserved");
        check(parsedAnalyzerState.style == "Cinematic film noir, 35mm lens, anamorphic flare", "PromptAnalyzer style not preserved");
        check(parsedAnalyzerState.softPrompt == true, "PromptAnalyzer softPrompt flag not preserved");
        check(!parsedAnalyzerState.getCombinedPrompt().empty(), "PromptAnalyzer getCombinedPrompt returned empty");

        // ImageAnalyzer contract
        auto imgAnalyzerNode = Canvas::NodeFactory::createImageAnalyzerNode(71, 600.0f, 600.0f);
        check(imgAnalyzerNode != nullptr, "createImageAnalyzerNode returned null");
        check(imgAnalyzerNode->getBounds().width == 340.0f && imgAnalyzerNode->getBounds().height == 480.0f, "ImageAnalyzer dimensions must be 340x480");
        check(std::abs(imgAnalyzerNode->getHeaderColor().x - 0.851f) < 0.05f, "ImageAnalyzer header color must be amber");
        check(imgAnalyzerNode->findPort("in_image") != nullptr, "ImageAnalyzer missing in_image");
        check(imgAnalyzerNode->findPort("out_description") != nullptr, "ImageAnalyzer missing out_description");
        check(imgAnalyzerNode->findPort("out_tags") != nullptr, "ImageAnalyzer missing out_tags");

        Core::Text::ImageAnalyzerNodeState imgAnalyzerState;
        imgAnalyzerState.imagePath = "path/to/detected_artifact.png";
        imgAnalyzerState.description = "A futuristic city skyline at twilight with flying vehicles";
        imgAnalyzerState.softPrompt = true;
        imgAnalyzerState.saveToNode(*imgAnalyzerNode);

        auto parsedImgAnalyzerState = Core::Text::ImageAnalyzerNodeState::fromNode(*imgAnalyzerNode);
        check(parsedImgAnalyzerState.imagePath == "path/to/detected_artifact.png", "ImageAnalyzer imagePath not preserved");
        check(parsedImgAnalyzerState.description == "A futuristic city skyline at twilight with flying vehicles", "ImageAnalyzer description not preserved");
        check(parsedImgAnalyzerState.softPrompt == true, "ImageAnalyzer softPrompt flag not preserved");

        // DataReader contract
        auto dataReaderNode = Canvas::NodeFactory::createDataReaderNode(72, 700.0f, 700.0f);
        check(dataReaderNode != nullptr, "createDataReaderNode returned null");
        check(dataReaderNode->getBounds().width == 360.0f && dataReaderNode->getBounds().height == 420.0f, "DataReader dimensions must be 360x420");
        check(std::abs(dataReaderNode->getHeaderColor().y - 0.600f) < 0.05f, "DataReader header color must be teal");
        check(dataReaderNode->findPort("in_data") != nullptr, "DataReader missing in_data");
        check(dataReaderNode->findPort("out_text") != nullptr, "DataReader missing out_text");
        check(dataReaderNode->findPort("out_images") != nullptr, "DataReader missing out_images");

        Core::Text::DataReaderNodeState dataReaderState;
        dataReaderState.text = "Extracted data content for node pipeline";
        dataReaderState.images = {"img1.png", "img2.png"};
        dataReaderState.selectedImageIndex = 1;
        dataReaderState.saveToNode(*dataReaderNode);

        auto parsedDataReaderState = Core::Text::DataReaderNodeState::fromNode(*dataReaderNode);
        check(parsedDataReaderState.text == "Extracted data content for node pipeline", "DataReader text not preserved");
        check(parsedDataReaderState.images.size() == 2, "DataReader images count not preserved");
        check(parsedDataReaderState.selectedImageIndex == 1, "DataReader selectedImageIndex not preserved");

        // Note contract
        auto noteNode = Canvas::NodeFactory::createNoteNode(73, 800.0f, 800.0f);
        check(noteNode != nullptr, "createNoteNode returned null");
        check(noteNode->getBounds().width == 340.0f && noteNode->getBounds().height == 360.0f, "Note dimensions must be 340x360");
        check(std::abs(noteNode->getHeaderColor().x - 0.840f) < 0.05f, "Note header color must be goldenrod");
        check(noteNode->findPort("in_prompt_data") != nullptr, "Note missing in_prompt_data");
        check(noteNode->findPort("out_note") != nullptr, "Note missing out_note");

        Core::Text::NoteNodeState noteState;
        noteState.text = "Documentation: connect image analyzer output to prompt processor for best results";
        noteState.activeTab = "reference";
        Core::Text::NoteReferenceItem refItem;
        refItem.id = "ref_1";
        refItem.image = "thumb.png";
        refItem.caption = "Lighting reference";
        noteState.references.push_back(refItem);
        noteState.saveToNode(*noteNode);

        auto parsedNoteState = Core::Text::NoteNodeState::fromNode(*noteNode);
        check(parsedNoteState.text == "Documentation: connect image analyzer output to prompt processor for best results", "Note text not preserved");
        check(parsedNoteState.activeTab == "reference", "Note activeTab not preserved");
        check(parsedNoteState.references.size() == 1 && parsedNoteState.references[0].caption == "Lighting reference", "Note references not preserved");

        // RerouteDot contract
        auto rerouteNode = Canvas::NodeFactory::createRerouteDotNode(74, 900.0f, 900.0f);
        check(rerouteNode != nullptr, "createRerouteDotNode returned null");
        check(rerouteNode->getBounds().width == 36.0f && rerouteNode->getBounds().height == 36.0f, "RerouteDot dimensions must be 36x36");
        check(rerouteNode->findPort("in") != nullptr, "RerouteDot missing in port");
        check(rerouteNode->findPort("out") != nullptr, "RerouteDot missing out port");

        // Scene round-trip with all R04 Pt.2 and R05 nodes
        Canvas::CanvasScene r04r05Scene;
        r04r05Scene.addEntity(analyzerNode);
        r04r05Scene.addEntity(imgAnalyzerNode);
        r04r05Scene.addEntity(dataReaderNode);
        r04r05Scene.addEntity(noteNode);
        r04r05Scene.addEntity(rerouteNode);

        auto r04r05Data = Serialization::SceneSerializer::serializeToByteArray(r04r05Scene, camera);
        Canvas::CanvasScene loadedR04R05Scene;
        Canvas::CanvasCamera loadedR04R05Camera;
        bool loadedR04R05Ok = Serialization::SceneSerializer::deserializeFromByteArray(r04r05Data, loadedR04R05Scene, loadedR04R05Camera);
        check(loadedR04R05Ok, "Deserialization of R04/R05 scene failed");
        auto loadedAnalyzer = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(70));
        auto loadedImgAnalyzer = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(71));
        auto loadedDataReader = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(72));
        auto loadedNote = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(73));
        auto loadedReroute = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(74));
        check(loadedAnalyzer && loadedImgAnalyzer && loadedDataReader && loadedNote && loadedReroute, "Not all R04/R05 nodes restored from scene");

        check(Core::Text::PromptAnalyzerNodeState::fromNode(*loadedAnalyzer).environment == "A moody rain-soaked alley in Neo-Tokyo", "Restored PromptAnalyzer environment mismatch");
        check(Core::Text::ImageAnalyzerNodeState::fromNode(*loadedImgAnalyzer).description == "A futuristic city skyline at twilight with flying vehicles", "Restored ImageAnalyzer description mismatch");
        check(Core::Text::DataReaderNodeState::fromNode(*loadedDataReader).images.size() == 2, "Restored DataReader images mismatch");
        check(Core::Text::NoteNodeState::fromNode(*loadedNote).references.size() == 1, "Restored Note references mismatch");


}
