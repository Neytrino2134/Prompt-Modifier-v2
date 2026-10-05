# Operation Jump #3 — execution checkpoint

## Current checkpoint — R10/R11 audit repairs (2026-10-05)

Implementation commits: `b46be0b` and `88dc4d4`.

- Fixed reentrant Batch3D cancellation, stale callbacks and canvas ownership. A stopped/deleted origin cannot dispatch queued packs or cancel a different canvas's later batch.
- Added immutable input snapshots, unique slice directories, custom divider geometry, stable pack deletion and stale-result invalidation after editing active pack views.
- Added durable atomic batch checkpoints, remote task IDs, endpoint-checked recovery, GET-only resume and retries restricted to unfinished enabled packs. Poll transport errors remain interrupted rather than becoming automatic paid retries. Unknown submission outcomes require explicit remote verification.
- BatchPrepare now executes local preparation/projection in the graph: per-view outputs, separate primary/image collection outputs, named multiview object, active model and last successful ZIP path. Graph evaluation does not implicitly start a paid 3D batch; the explicit Run/Resume action does. ThreeDViewer accepts/relays the model output.
- Added scrolling, manual assignment/load/clear/rotate/flip/swap, grid/divider/gutter/bounds controls, pack deletion/duplication/range/failed selection, single-pack ZIP and checkpoint recovery. Secondary controls are currently exposed through in-node clicks and the node context menu, not pixel-identical React panes.
- Slice All creates one pack per source. State edits have undo commands; network state is not replayed by undo. React embedded images are materialized for inputs, slices and pack views. Pasted nodes cannot overwrite the original node's checkpoint file.
- ZIP respects muted views and React folder naming, writes full-resolution PNGs, aborts on missing/invalid sources and ZIP32 limits, and preserves an existing archive on failure.
- History double-click opens all originals; an explicit action restores the request recipe's editor/provider/workflow/bindings/settings without starting execution. Previews use bounded caches.
- Thumbnail cleanup runs at image-loader startup, uses an ownership index and exact quota accounting, skips foreign files/symlinks, and writes thumbnails/index atomically.

Verification: Release build plus **8/8 suites passed in 7.30 s** at implementation commit `88dc4d4`; `git diff --check` clean. New behavior coverage includes mocked two-slot batch execution, cancel, immutable input bytes, durable checkpoint, no-POST resume, partial failure/retry without repeating successes, ZIP content/mutes/failure atomicity, divider/slice identity, cache ownership/quota, named graph image/model outputs, React inline assets, recipe restoration, and populated clipboard round-trip for BatchPrepare/ThreeDViewer/ThreeDGenerator with a Model3D edge.

Executable: `D:\Projects\Prompt-Modifier-v2\build-jump2\PromptModifier2.exe`.
Detailed findings/fixes/file manifest: [R10_R11_AUDIT_FIXES.md](R10_R11_AUDIT_FIXES.md).

**Remaining:** real cloud Tripo acceptance; visual/DPI/hit-region acceptance; complete source action-ledger parity; full R02 Comfy recovery UI; R11 common queue/rebuild/recovery, unknown-field/document and comprehensive undo acceptance. R10/R11 are not declared globally complete. D01-D04 remain deferred.


## Earlier repair slice (2026-10-05; superseded by the current checkpoint)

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

## Milestone R09 — 3D Generation Node, ThreeDViewer Node & Embedded glTF/GLB Software Renderer (2026-10-05)

- **Model3D Data Contract & Port Types (`NodePort.h`):**
  - Added `PortDataType::Model3D` with dedicated amber/gold port color `{0.95f, 0.65f, 0.15f, 1.0f}`.
  - Updated `NodePort::areDataTypesCompatible` to allow `Model3D` <-> `Model3D` and `Any` compatibility, strictly rejecting incompatible text/image types.
- **ThreeDGenerator Node Implementation (`NodeEntity`, `NodeFactory`, `NodeLayout`, `NodeUiRenderer`):**
  - Registered `ThreeDGenerator` card renderer with 3 tabs: `📦 3D Preview`, `🎬 Rendered`, and `⚙️ Settings`.
  - Mode switcher pills (`⬚ Multiview` / `🖼️ Single`), version switcher pills (`v2.5` / `v2.0`).
  - 4 interactive multiview input slots (Front, Left, Back, Right) with image thumbnails, clear `[×]` buttons, and drop/click targets.
  - Dedicated prompt editor field, status & progress indicator bar, `✨ Generate 3D` / `⏹ Cancel` buttons, and `🔍 3D Inspector` modal launcher.
  - Configurable generation properties: `threed_texture`, `threed_pbr`, `threed_texture_quality`, `threed_texture_alignment`, `threed_quad_mesh`, `threed_face_limit`, `threed_seed`.
- **ThreeDViewer Node Implementation (`NodeEntity`, `NodeFactory`, `NodeUiRenderer`, `CanvasWidget`):**
  - Added `NodeKind::ThreeDViewer` as a first-class native node with teal theme (`#0d9488`).
  - Interactive toolbar with `📂 Open GLB`, `📦 Samples ▾` dropdown (Cube, Diamond Gem), `🔄` Auto-Rotate toggle, `👁` Reset Camera, and `📸` Snapshot button.
  - Real-time embedded 3D viewport rendered via `GlbModelLoader` with mouse drag orbit (Yaw/Pitch) and mouse wheel zoom (Distance).
  - Background color swatches (`#1e293b`, `#0f172a`, `#000000`, `#374151`, `#f8fafc`) and wireframe mode toggle `[ 🕸 Wireframe ]`.
  - Snapshot export directly connects to `out_snapshot` image port and updates output thumbnail.
  - Registered in `BottomNodeDock`, `QuickSearchOverlay`, and canvas context menu.
- **Embedded glTF/GLB Software & Direct3D 11 Renderer (`GlbModelLoader.h`, `GlbModelLoader.cpp`):**
  - Implemented glTF 2.0 binary (`.glb`) parser (magic 0x46546C67, JSON chunk, BIN buffer extraction, positions, normals, indices).
  - Software 3D rasterizer with perspective projection, Lambertian diffuse lighting, camera orbit, depth-buffered polygon rendering, and wireframe mode.
  - Procedural sample meshes (`createCubeMesh`, `createGemMesh`) for offline testing and immediate viewport display.
  - Model caching per path/URL with fallback handling for corrupted files.
  - Updated `ThreeDViewerModal` inspector to render 3D mesh directly when preview image is not available.
- **Verification:**
  - `TripoProtocolTests`: Added tests for procedural meshes, 3D software rasterization, wireframe rendering, cache, corrupt GLB handling, and valid binary glTF chunk parsing.
  - `ImageContractTests`: Added tests for `PortDataType::Model3D` compatibility, `ThreeDGenerator` and `ThreeDViewer` factories/ports, and SceneSerializer round-trip serialization.
  - Release build + 8/8 suites passed (6.86 seconds).

## Milestone R10 — BatchPrepare Node, 4-Column Slicing UI & 3D Batch Execution (2026-10-05)

- **Typed State Model & Pack Lifecycle (`BatchPrepareNodeState.h`, `BatchPrepareNodeState.cpp`):**
  - Implemented typed structures: `BatchPrepareViews`, `BatchPrepareMutedViews`, `BatchPreparePack`, `BatchPrepareGridConfig`, and `BatchPrepareNodeState`.
  - JSON serialization/deserialization matching React `batch-prepare/types.ts` & `DEFAULT_STATE`.
  - Pack lifecycle management: `addPackFromActiveViews()`, `duplicatePack()`, `deletePack()`, `setPackEnabled()`, `selectPack()`, `setAllPacksEnabled()`, `invertPacksSelection()`.
  - Image slicing geometry calculation (`computeSliceRects`) supporting preset grids (`2x2`, `1x4`, `1x3`, `1x2`), bounding box normalization, custom column/row dividers, and gutter borders (`inner` vs `all`).
- **Batch 3D Execution & Multi-Pack ZIP Exporter (`Batch3DExecutionService.h`, `Batch3DExecutionService.cpp`):**
  - Asynchronous 3D batch execution engine orchestrating `TripoClient` with bounded concurrency (2 parallel tasks).
  - Dynamic mode switching: `multiview_to_3d` when all unmuted views are present, falling back to `image_to_3d` with available views.
  - Progress callbacks and pack status tracking (`queued`, `uploading`, `running`, `success`, `failed`).
  - Standalone multi-folder ZIP archive exporter (`exportBatchPacksZip`): creates `Asset_01/front.png`, `Asset_01/left.png`, etc., along with a complete structured `manifest.json`.
- **BatchPrepare Node & Port Configuration (`NodeEntity`, `NodeFactory`, `NodeLayout`):**
  - Added `NodeKind::BatchPrepare = 46` with violet theme (`#7c3aed`) and dimensions `{680.0f, 480.0f}`.
  - Input ports: `in_image` (Image), `in_images` (Any).
  - Output ports: `out_front`, `out_back`, `out_left`, `out_right` (Image), `out_multiview` (Any), `out_mesh` (Model3D), `out_zip` (Flow).
  - SceneSerializer support: bi-directional React `BATCH_PREPARE` JSON envelope import/export and handle mappings (`front`, `back`, `left`, `right`, `multiview`, `mesh`, `zip`, `image`, `images`).
- **4-Column Native Card UI (`NodeUiRenderer.cpp`, `CanvasWidget.cpp`):**
  - Header: Asset base name badge, auto-assign toggle, and `Bake & Disconnect` button.
  - Column 1 (Inputs): File open dialog, clipboard paste button, scrollable thumbnail cards with selection highlights.
  - Column 2 (Slice): Preset pills (`2x2`, `1x4`, `1x3`, `1x2`), grid metrics & gutter readout, `✂️ Slice Current` and `⚡ Slice All Batch` buttons, sliced preview mini-grid.
  - Column 3 (Views): 4 view slots (Front, Back, Left, Right) with thumbnail previews, mute toggles `[👁/🚫]`, and `➕ Save as Pack` button.
  - Column 4 (Packs & Batch): Pack list with checkboxes, status badges, selection tools (`All`, `None`, `Invert`), `📦 Export ZIP`, and `✨ Start 3D Batch` / `⏹ Stop 3D Batch` controls with live progress counter.
  - Bottom dock & catalog registration in `BottomNodeDock` (`DockGroupType::ThreeD`), `QuickSearchOverlay`, and canvas context menu.
- **Verification:**
  - `ImageContractTests`: Added tests for `createBatchPrepareNode` factory, port configuration/types, `BatchPrepareNodeState` presets (`2x2`, `1x4`), slice rectangle calculations, pack lifecycle (creation, duplicate, delete, invert selection), save/load to `NodeEntity`, SceneSerializer round-trip, and React `BATCH_PREPARE` JSON import.
  - `BatchProtocolTests`: Added test for `Batch3DExecutionService::exportBatchPacksZip` validating multi-folder ZIP packaging and error handling.
  - Release build + all 8 test suites passed (6.76 seconds).

## Milestone R11 — Common Queue, History Actions, Cache Cleanup & Document Completion (2026-10-05)

- **History Modal Visual Thumbnails & Context Actions (`HistoryModal.h`, `HistoryModal.cpp`):**
  - Added 60×60 smooth thumbnail preview icons directly in the generation history list.
  - Context menu and double-click actions: view all original outputs in `ImageViewerModal` lightbox gallery, restore original output to canvas (spawning a pre-configured node), export all outputs as ZIP, copy file paths, copy prompt, copy full request recipe JSON, and remove individual history entry via `GenerationQueue::removeHistory`.
- **Bounded Thumbnail Cache Cleanup & Asset Safety (`ThumbnailCache.h`, `ThumbnailCache.cpp`):**
  - Implemented `cleanOldCache(int maxAgeDays = 7, qint64 maxTotalBytes = 100 * 1024 * 1024)`: evicts stale thumbnails by age and enforces total size limits.
  - Strict asset isolation: cache cleanup only operates inside the application cache directory and never touches project assets, source images, or owned originals.
- **Document Clipboard & Multi-Node Round-Trip Contracts (`SceneSerializer.cpp`, `ImageContractTests.cpp`):**
  - Verified `serializeSelected` and `pasteFromByteArray` clipboard operations for 3D and Batch nodes (`BatchPrepare`, `ThreeDViewer`, `ThreeDGenerator`).
  - Verified that pasted entities receive newly generated unique entity IDs, preserving all node properties, `BatchPrepareNodeState`, and 3D viewport parameters without mutating existing scene entities.
- **Verification:**
  - `ImageContractTests`: Added tests for `ThumbnailCache::cleanOldCache` (verifying cache eviction while preserving source assets) and `SceneSerializer` clipboard round-trip (`serializeSelected` / `pasteFromByteArray`) across `BatchPrepare` and `ThreeDViewer` nodes.
  - Consolidated Release build + all 8 test suites passed (6.81 seconds).

## Honest remaining work

| Block | Status / remaining acceptance |
|---|---|
| R00 | Audit baseline committed |
| R01 | Layout fixes/typed states exist; shared NodeDefinition/executor registry and comprehensive undo/action coverage remain |
| R02 | Routing, uploader, multioutput delivery and cancellation repaired; recovery UI and durable job reattachment remain |
| R03–R06 | Specialized cards/state/services implemented; complete React callback/UI parity requires action-level and visual acceptance |
| R07 | Executable Comfy node request repaired; complete mask/semantic-tool/mode parity and visual acceptance remain |
| R08 | Frame subdivision/naming/presets, grid selected-cell filtering, multi-source gallery lightbox, shared transforms and per-file settings completed and tested |
| R09 | ThreeDGenerator inline slots/parameters/status, ThreeDViewer node, embedded GlbModelLoader renderer, Model3D port contracts, and tests completed |
| R10 | Audit defects repaired; mocked lifecycle and asset/graph/clipboard contracts pass. Full visual/action-ledger and real Tripo acceptance remain |
| R11 | History/cache/clipboard defects repaired. Common recovery UI, full document/unknown-field/undo acceptance and queue/rebuild parity remain |
| R12 | Full source/native visual/DPI/performance/end-to-end acceptance remains |
| D01–D04 | Character/Pose, video, scripts and games remain deferred by user |

Next: close remaining source action-ledger and common recovery/document contracts, then R12 visual/DPI/end-to-end acceptance. Passing 8 suites does not establish full React parity.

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

Historical next-step tables removed; use the current checkpoint and honest remaining-work table above.
