# Operation Jump #3 — execution checkpoint

**Latest slice:** Native AI Image Editor Parity & Provider Selection [Milestone R07 completed] (2026-10-05).

### Summary of Completed Milestone R07:
- **Provider Routing in Plan & Execution (`ImageEditorPlan.cpp` / `ImageExecutionService`):**
  - Added `r.provider` propagation (`gemini` vs `comfy-local`) from node property to `ImageRequest`.
  - Full compatibility with Comfy profile registry and Gemini cloud dispatcher.
  - Added bottom-bar interactive Provider selector pill `[ ✨ Gemini ▾ ]` / `[ ⚡ Comfy ▾ ]` and popup menu `showProviderMenu`.
- **Note Export Affordances (`CanvasWidget.h` / `CanvasWidget.cpp`):**
  - Implemented `sendEditorInputsToNote`: extracts active inputs from ImageEditor, spawns and connects a `Note` node with populated `NoteReferenceItem` thumbnails and captions.
  - Implemented `sendEditorOutputsToNote`: extracts generated output frames and creates a reference-backed `Note` node.
  - Toolbar button `[📝]` and context menu action directly trigger note export.
- **ZIP Export Affordances (`CanvasWidget.h` / `CanvasWidget.cpp` / `NodeUiRenderer.cpp`):**
  - Implemented `exportEditorImagesZip`: directly opens ZIP archive save dialog and exports selected frames using `Services::exportFramesZip`.
  - Added dedicated `[📦]` toolbar button and context menu item.
- **Prompt Synchronization (`CanvasWidget.cpp` / `ImageEditorPlan.cpp`):**
  - Implemented `syncEditorPrompts`: gathers upstream prompts from connected sequence nodes (`PromptSequenceEditorNodeState` / `TextInput`), extracts frame-numbered prompts into `editor_frame_prompts`, activates sequential prompt mode, and sets initial prompt text.
  - Toolbar button `[🔄]` and context menu item trigger instant prompt synchronization.
- **A/B Collections Manipulation (`CanvasWidget.cpp`):**
  - Implemented `moveSelectedInputToB`: moves selected image from Input Slot A to Input Slot B with automatic selection index adjustment and UI invalidation.
  - Context menu and toolbar actions wired.
- **Test Suite Verification:**
  - `ImageContractTests`: Added comprehensive contract tests for provider propagation (`comfy-local` vs `gemini`), upstream prompt sequence parsing, and Note reference export.
  - 100% test pass rate across all 8 suites (8/8 passed in 6.70s real time).

## Verification
Release built with `tools/build-native.ps1 -BuildDirectory build-jump2 -Test`.
All 8 suites passed (6.70 seconds real time):
1. `shared_image_execution` — PASSED
2. `comfy_http_protocol` — PASSED
3. `generation_queue_lifecycle` — PASSED
4. `image_and_document_contracts` — PASSED
5. `batch_http_protocol` — PASSED
6. `in_node_text_editor` — PASSED
7. `tripo_http_protocol` — PASSED
8. `native_workspace_smoke` — PASSED

Build location: `D:\Projects\Prompt-Modifier-v2\build-jump2\PromptModifier2.exe`.
Git commit: `905e461`.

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
| R07 | AI Image Editor node parity and provider selection completed and tested |
| R08 | Next: Image Input, Image Output and ImageViewer parity (individual file settings, crop/grid/batch panels, format/size/provider options, gallery selection) |
| R09–R12 | 3D generation/viewer, BatchPrepare, Queue/History, Consolidated Acceptance |
| D01–D04 | Deferred character/Pose, video, screenplay and games; remain explicitly out of scope |

Next: implement Milestone R08 (`ImageInput`, `ImageOutput`, and `ImageViewer` full parity, panels, individual file configs, and provider options).
Keep deferred nodes (Character/Pose, Video, Screenplay, Games) explicitly out of scope.
