# Operation Jump #3 — execution checkpoint

## Current verified repair slice (2026-10-05)

This section supersedes earlier full-parity completion labels below.
- Existing unverified R08 changes preserved in checkpoint `922a547` before repairs.
- Shared `ComfyWorkflow::prepareNode` builds executable API graph, normalized endpoint, selected outputs, prompt binding and A/B/mask bindings for AI Image Editor, Image Output and Comfy Workflow.
- Editor retains separate A/B identities per frame; binding count/type/collisions and unsupported Comfy + Gemini Batch/outpaint combinations fail before queue admission. Internal workflow prompt permits empty node prompt.
- Provider menu opens reusable Comfy settings. Image node settings do not launch an independent runner or overwrite node-owned image collections/prompt. Inspector preserves ordered multi-image bindings.
- Fixed inherited R08 compiler errors in crop/frame/ZIP controls and missing request encoding fields. Gemini local output encoding supports PNG/JPEG/WebP; cloud API is not given unsupported quality parameters. Comfy originals retain their native bytes.
- Text/chat/sequence executors read launch configuration snapshots instead of live edited settings. Imported sequence selection and gallery navigation are bounded; empty/missing gallery sources clear the old preview.
- `ComfyWorkflowRunner --editor --run` exercises the same editor planner, profile resolver, original uploader and common queue as the app, with private journals.
- Consolidated Release build + 8/8 suites passed (6.58 seconds). Includes actual editor graph/provider projection, binding rejection, real JPEG bytes and gallery-state checks.
- Live Qwen editor-planner acceptance PASSED on RTX 4090: original A/B uploads, external prompt injection, Completed queue/job, 928 x 928 PNG, server/native SHA256 equality. See [evidence](LIVE_QWEN_EDITOR_ACCEPTANCE.md).

## R08 processing slice & frame/cell parity

- Added shared ImageInputService for graph, input ZIP and Note exports: full/crop/frames/grid/batch transforms use original-resolution pixels and persistent content-addressed slice assets.
- Batch crop/grid actually applies per-file settings; selected-file changes and Apply to all / Reset now alter execution. Custom divider geometry and pixel gutters affect slices; grid preview uses the same cell geometry.
- Missing files, invalid/outside rectangles, excessive output counts and gutters removing entire cells fail explicitly.
- Native save/load retains batch files and selected file/frame. Clipboard serialization uses the full document schema and retains image collections/history/settings rather than a reduced duplicate serializer.
- Implemented full Multiple Frames subdivision: `FrameItem` model with `cols`, `rows`, dividers, and naming (`frame_1_r1c1`); preset layouts (`1×2`, `1×3`, `2×1`, `2×2`); aspect ratio presets (`1:1`, `16:9`, `9:16`, `4:3`, `3:4`, `full`); dimension steppers; live overlay dashed inner sub-grid lines and subcell badges.
- Implemented Grid `selectedCells` filtering and toggling in `computeGridSliceRects()`: graph execution, ZIP exports, and Note references automatically export only selected cells when filtered; visual overlay differentiates selected vs dimmed unselected cells with click/Ctrl-click toggle.
- Extended `ImageViewerModal` multi-source gallery lightbox across `ImageViewer`, `ImageOutput`, `ImageInput` batch, and `ImageEditor`.
- Release + all 8 suites passed (6.54 seconds); frame subdivision, aspect ratios, layout presets, and selected-cell filtering covered with dedicated contract tests.

## Queue/history and UI responsiveness slice

- Common queue persists a versioned request recipe: logical and resolved provider, workflow/output/prompt/image bindings, server, image roles/paths, original-byte hashes where captured, dimensions/options, frame and origin token. Raw image bytes and API keys are not stored in the recipe.
- Older journal entries load without recipes. Interrupted requests remain interrupted; no automatic paid resubmission was introduced.
- History presents every original output via gallery, per-image restore-to-canvas, ZIP export, path/prompt/recipe copy and single-entry removal. Search includes provider/origin/all output paths. Removing a record does not delete owned originals.
- ImageInput graph transforms execute on the worker pool with an immutable configuration, then project on the UI thread after run/lifetime/origin-instance checks. Cancellation or replacement cannot attach late slices to another node.
- Final Release build and all 8 suites passed (6.65 seconds); persisted recipe identity/history deletion and background replacement suppression covered. CLI live Qwen evidence remains valid for the planner/provider path; full UI acceptance remains open.
- Remaining R11: safe remote-job recovery/reattachment UI, retry/rebuild contracts, full asset ownership/cache cleanup and advanced document/action parity. History improvements do not complete R11.

## Honest remaining work

| Block | Status / remaining acceptance |
|---|---|
| R00 | Audit baseline committed |
| R01 | Layout fixes/typed states exist; shared NodeDefinition/executor registry and comprehensive undo/action coverage remain |
| R02 | Routing, uploader, multioutput delivery and cancellation repaired; recovery UI and durable job reattachment remain |
| R03–R06 | Specialized cards/state/services implemented; complete React callback/UI parity requires action-level and visual acceptance |
| R07 | Executable Comfy node request repaired; complete mask/semantic-tool/mode parity and visual acceptance remain |
| R08 | Frame subdivision/naming/presets, grid selected-cell filtering, multi-source gallery lightbox, shared transforms and per-file settings completed and tested |
| R09 | Actual embedded 3D viewer and complete inline generation UI remain |
| R10 | BatchPrepare typed packs/four-column UI/3D batch execution remain |
| R11 | Request recipes and multioutput history actions implemented; recovery/retry/asset ownership and complete document contracts remain |
| R12 | Full source/native visual/DPI/performance/end-to-end acceptance remains |
| D01–D04 | Character/Pose, video, scripts and games remain deferred by user |

Next: implement Milestone R09 (ThreeDGenerator inline slots/settings/status and embedded native D3D11 GLB viewer viewport). Comfy remote recovery remains a cross-cutting priority. Passing 8 suites does not establish full React parity.

---

## Historical R07 report (claims narrowed by current checkpoint)


**Latest slice:** Native AI Image Editor Parity & Provider Selection [Milestone R07 completed] (2026-10-05).

### Summary of Completed Milestone R07:
- **Provider Routing in Plan & Execution (`ImageEditorPlan.cpp` / `ImageExecutionService`):**
  - Added `r.provider` propagation (`gemini` vs `comfy-local`) from node property to `ImageRequest`.
  - Provider selection was added here; executable workflow/binding preparation was missing and repaired in the current slice.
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
