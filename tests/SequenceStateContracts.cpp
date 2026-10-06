#include "ImageContractSupport.h"

void SequenceStateContracts(QTemporaryDir& dir, QImage& image, const QString& path, QString& error) {
        // Milestone R06: PromptSequenceEditor contract
        auto seqNode = Canvas::NodeFactory::createPromptSequenceEditorNode(75, 1000.0f, 1000.0f);
        check(seqNode != nullptr, "createPromptSequenceEditorNode returned null");
        check(seqNode->getBounds().width == 380.0f && seqNode->getBounds().height == 480.0f, "PromptSequenceEditor dimensions must be 380x480");
        check(std::abs(seqNode->getHeaderColor().x - 0.659f) < 0.05f, "PromptSequenceEditor header color must be fuchsia");
        check(seqNode->findPort("in_sequence") != nullptr, "PromptSequenceEditor missing in_sequence");
        check(seqNode->findPort("in_prompt") != nullptr, "PromptSequenceEditor missing in_prompt");
        check(seqNode->findPort("out_sequence") != nullptr, "PromptSequenceEditor missing out_sequence");
        check(seqNode->findPort("out_prompt_data") != nullptr, "PromptSequenceEditor missing out_prompt_data");
        check(seqNode->findPort("out_all_data") != nullptr, "PromptSequenceEditor missing out_all_data");

        Core::Sequence::PromptSequenceEditorNodeState seqState;
        seqState.instruction = "Apply cinematic moody lighting across all scenes";
        seqState.styleOverride = "Cyberpunk Neo-Noir";
        seqState.model = "gemini-2.5-pro";
        seqState.targetLanguage = "en";
        Core::Sequence::PromptSequenceItem sceneItem1;
        sceneItem1.sceneNumber = 1;
        sceneItem1.sceneTitle = "Opening shot";
        sceneItem1.prompt = "Wide shot of wet street with reflections";
        sceneItem1.videoPrompt = "Slow pan down from skyscraper to street";
        seqState.addSourcePrompt(sceneItem1);
        Core::Sequence::PromptSequenceItem sceneItem2;
        sceneItem2.sceneNumber = 2;
        sceneItem2.sceneTitle = "Character intro";
        sceneItem2.prompt = "Close up on detective holding umbrella";
        seqState.addSourcePrompt(sceneItem2);
        seqState.saveToNode(*seqNode);

        auto parsedSeqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*seqNode);
        check(parsedSeqState.instruction == "Apply cinematic moody lighting across all scenes", "PromptSequenceEditor instruction not preserved");
        check(parsedSeqState.styleOverride == "Cyberpunk Neo-Noir", "PromptSequenceEditor styleOverride not preserved");
        check(parsedSeqState.sourcePrompts.size() == 2, "PromptSequenceEditor sourcePrompts count not preserved");
        check(parsedSeqState.sourcePrompts[0].prompt == "Wide shot of wet street with reflections", "PromptSequenceEditor scene prompt not preserved");
        check(parsedSeqState.getCombinedSourcePrompts().find("Wide shot") != std::string::npos, "PromptSequenceEditor combined source prompts mismatch");

        // Milestone R06: ImageSequenceGenerator contract
        auto imgSeqNode = Canvas::NodeFactory::createImageSequenceGeneratorNode(76, 1100.0f, 1100.0f);
        check(imgSeqNode != nullptr, "createImageSequenceGeneratorNode returned null");
        check(imgSeqNode->getBounds().width == 400.0f && imgSeqNode->getBounds().height == 520.0f, "ImageSequenceGenerator dimensions must be 400x520");
        check(std::abs(imgSeqNode->getHeaderColor().x - 0.882f) < 0.05f, "ImageSequenceGenerator header color must be rose");
        check(imgSeqNode->findPort("in_prompts") != nullptr, "ImageSequenceGenerator missing in_prompts");
        check(imgSeqNode->findPort("in_images") != nullptr, "ImageSequenceGenerator missing in_images");
        check(imgSeqNode->findPort("out_images") != nullptr, "ImageSequenceGenerator missing out_images");
        check(imgSeqNode->findPort("out_prompts") != nullptr, "ImageSequenceGenerator missing out_prompts");
        check(imgSeqNode->findPort("out_data") != nullptr, "ImageSequenceGenerator missing out_data");

        Core::Sequence::ImageSequenceGeneratorNodeState imgSeqState;
        imgSeqState.model = "imagen-3.0-generate-002";
        imgSeqState.aspectRatio = "16:9";
        imgSeqState.resolution = "2K";
        imgSeqState.autoCrop169 = true;
        Core::Sequence::ImageSequenceItem frame1;
        frame1.frameNumber = 1;
        frame1.sceneTitle = "Scene 1: Establishing";
        frame1.prompt = "Futuristic city street at dusk";
        frame1.imagePath = "path/to/frame1.png";
        imgSeqState.addFrame(frame1);
        Core::Sequence::ImageSequenceItem frame2;
        frame2.frameNumber = 2;
        frame2.sceneTitle = "Scene 2: Alleyway";
        frame2.prompt = "Dark alley with neon sign flickering";
        frame2.imagePath = "path/to/frame2.png";
        imgSeqState.addFrame(frame2);
        Core::Sequence::SequenceCharacterConcept concept1;
        concept1.id = "concept_hero";
        concept1.name = "Detective Miller";
        concept1.prompt = "weathered man in trench coat";
        imgSeqState.concepts.push_back(concept1);
        imgSeqState.saveToNode(*imgSeqNode);

        auto parsedImgSeqState = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*imgSeqNode);
        check(parsedImgSeqState.model == "imagen-3.0-generate-002", "ImageSequenceGenerator model not preserved");
        check(parsedImgSeqState.aspectRatio == "16:9", "ImageSequenceGenerator aspectRatio not preserved");
        check(parsedImgSeqState.autoCrop169, "ImageSequenceGenerator autoCrop169 not preserved");
        check(parsedImgSeqState.frames.size() == 2, "ImageSequenceGenerator frames count not preserved");
        check(parsedImgSeqState.concepts.size() == 1 && parsedImgSeqState.concepts[0].name == "Detective Miller", "ImageSequenceGenerator concepts not preserved");
        check(parsedImgSeqState.getGeneratedImagePaths().size() == 2, "ImageSequenceGenerator generated image paths count mismatch");

        // Scene round-trip for R06 sequence nodes
        Canvas::CanvasScene r06Scene;
        r06Scene.addEntity(seqNode);
        r06Scene.addEntity(imgSeqNode);

        auto r06Data = Serialization::SceneSerializer::serializeToByteArray(r06Scene, camera);
        Canvas::CanvasScene loadedR06Scene;
        Canvas::CanvasCamera loadedR06Camera;
        bool loadedR06Ok = Serialization::SceneSerializer::deserializeFromByteArray(r06Data, loadedR06Scene, loadedR06Camera);
        check(loadedR06Ok, "Deserialization of R06 scene failed");

        auto loadedSeq = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR06Scene.getEntity(75));
        auto loadedImgSeq = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR06Scene.getEntity(76));
        check(loadedSeq && loadedImgSeq, "Not all R06 nodes restored from scene");

        auto restoredSeqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*loadedSeq);
        check(restoredSeqState.instruction == "Apply cinematic moody lighting across all scenes", "Restored PromptSequenceEditor instruction mismatch");
        check(restoredSeqState.sourcePrompts.size() == 2, "Restored PromptSequenceEditor sourcePrompts mismatch");

        auto restoredImgSeqState = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*loadedImgSeq);
        check(restoredImgSeqState.frames.size() == 2, "Restored ImageSequenceGenerator frames mismatch");
        check(restoredImgSeqState.concepts.size() == 1, "Restored ImageSequenceGenerator concepts mismatch");


}
