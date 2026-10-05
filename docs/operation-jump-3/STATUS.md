# Operation Jump #3 — execution checkpoint

**Latest slice:** Native Prompt and Image Sequence Nodes (PromptSequenceEditor, ImageSequenceGenerator) [Milestone R06 completed] (2026-10-05).

### Summary of Completed Milestone R06:
- **Typed State Models & Serialization (`SequenceNodeStates.h` / `SequenceNodeStates.cpp`):**
  - `PromptSequenceItem`: `frameNumber`, `sceneNumber`, `sceneTitle`, `prompt`, `videoPrompt`, `context`, `usedCharacters`, `isChecked`, JSON round-trip serialization.
  - `PromptSequenceEditorNodeState`: `instruction`, `sourcePrompts`, `modifiedPrompts`, `targetLanguage`, `model`, `styleOverride`, `includeVideoPrompts`, `selectedFrameIndex`, `addSourcePrompt()`, `removeSourcePrompt()`, `reorderSourcePrompt()`, `moveModifiedToSource()`, `getCombinedSourcePrompts()`, JSON serialization with `react_original_node` fallback.
  - `ImageSequenceItem`: `frameNumber`, `sceneNumber`, `sceneTitle`, `prompt`, `videoPrompt`, `imagePath`, `status` (`pending`, `generating`, `completed`, `error`), `errorMessage`, `isChecked`, JSON serialization.
  - `SequenceCharacterConcept`: `id`, `alias`, `name`, `prompt`, `imagePath`, `description`, JSON serialization.
  - `ImageSequenceGeneratorNodeState`: `frames`, `concepts`, `model`, `aspectRatio`, `resolution`, `autoCrop169`, `selectedFrameIndex`, `addFrame()`, `removeFrame()`, `clearImages()`, `clearPrompts()`, `clearAll()`, `getGeneratedImagePaths()`, JSON serialization.
- **Node Geometry, Header Colors & Ports (`NodeEntity.cpp` / `NodeFactory.cpp`):**
  - `PromptSequenceEditor`: 380x480 geometry, Fuchsia header (`#a855f7`), ports: `in_sequence`, `in_prompt`, `out_sequence`, `out_prompt_data`, `out_all_data`. Default 3-scene state populated.
  - `ImageSequenceGenerator`: 400x520 geometry, Rose header (`#e11d48`), ports: `in_prompts`, `in_images`, `out_images`, `out_prompts`, `out_data`. Default 3-frame state populated.
- **Node Layout Standardization (`NodeLayout.cpp`):**
  - Confined text field bounds to avoid card-level button overlaps.
  - `PromptSequenceEditor`: instructions field at top (`fieldKey = "instructions"`, 46px) and selected scene prompt at bottom (`fieldKey = "content"`, 54px).
  - `ImageSequenceGenerator`: prompt for selected frame (`fieldKey = "content"`, 52px).
- **In-Node Text Controller (`CanvasTextController.cpp`):**
  - Updated `startEditing` and `flushToNode` to read and write to `PromptSequenceEditorNodeState` (`instructions` and `content` for selected scene prompt) and `ImageSequenceGeneratorNodeState` (`content` for selected frame prompt).
- **In-Node Direct3D / QPainter Card UI Rendering (`NodeUiRenderer.cpp`):**
  - `PromptSequenceEditor`: Model toggle pill (`⚡Flash` vs `⭐Pro`), `+ Add Scene` pill, instructions text area, middle scenes list with `[S1]`, `[S2]` badges and prompt snippets, selected scene prompt field, and bottom action buttons (`✨ Modify Sequence` and `📋 Copy`).
  - `ImageSequenceGenerator`: Top frame preview slot with scaled image or placeholder and `🎬 Frame X / Total` badge, frame scrubber / carousel with numbered chips (rose active highlight), frame prompt field, and bottom action buttons (`▶️ Generate Sequence` and `🗑️ Clear`).
- **Interactive Canvas Handling (`CanvasWidget.h` / `CanvasWidget.cpp`):**
  - Mouse click interceptors and triggers: `handlePromptSequenceEditorMousePress`, `triggerPromptSequenceModify`, `handleImageSequenceGeneratorMousePress`, `triggerImageSequenceGenerate`.
- **Graph Execution Pipeline (`GraphExecutionEngine.cpp`):**
  - `PromptSequenceEditor`: Processes upstream prompts or instructions, outputs combined prompts and JSON `out_all_data`.
  - `ImageSequenceGenerator`: Gathers upstream connected texts and images into frame states, outputs generated images and sequence data.
- **Test Suite Verification:**
  - `ImageContractTests`: Added comprehensive contract assertions and scene round-trip serialization tests for both sequence node types.
  - `InNodeTextEditorTests`: Added layout geometry and interactive text editing tests for all newly added sequence fields and nodes.
  - 100% test pass rate across all 8 suites (8/8 passed).

## Verification
Release built with `tools/build-native.ps1 -BuildDirectory build-jump2 -Test`.
All 8 suites passed (6.40 seconds real time):
1. `shared_image_execution` — PASSED
2. `comfy_http_protocol` — PASSED
3. `generation_queue_lifecycle` — PASSED
4. `image_and_document_contracts` — PASSED
5. `batch_http_protocol` — PASSED
6. `in_node_text_editor` — PASSED
7. `tripo_http_protocol` — PASSED
8. `native_workspace_smoke` — PASSED

Build location: `D:\Projects\Prompt-Modifier-v2\build-jump2\PromptModifier2.exe`.
Git commit: `2e52bff`.

## Remaining work / next slice

| Plan block | Current state |
|---|---|
| R00 | Audit and baseline committed before implementation |
| R01 | Node layout standardization: Comfy and GeminiChat text-field overlaps repaired; composer/in-node bounds applied |
| R02 | Endpoint/profile selection, shared validation, basic window-independent projection, busy/cancel lifecycle, and multipart uploads implemented |
| R03 | Gemini Chat native conversation model, multi-turn service, personas, and rich in-node card interface completed |
| R04 | Prompt Processor, Translator, Prompt Sanitizer, Prompt Analyzer, Image Analyzer completed and tested |
| R05 | DataReader, Note, RerouteDot completed and tested |
| R06 | Prompt Sequence Editor & Image Sequence Generator completed and tested |
| R07 | Next: AI Image Editor node parity and provider selection (A/B collections, frame prompts, masks, semantic transforms, ZIP/library, Gemini/Comfy profiles) |
| D01–D04 | Deferred character/Pose, video, screenplay and games; remain explicitly out of scope |

Next: implement Milestone R07 (`ImageEditorNode` inline card enhancements, A/B collection controls, frame prompt synchronization, and provider routing).
Keep deferred nodes (Character/Pose, Video, Screenplay, Games) explicitly out of scope.
