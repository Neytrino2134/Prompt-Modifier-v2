# ComfyUI support: system preparation, refactoring, and implementation plan

Status: IN PROGRESS — Operation Jump #2. Follow milestone evidence in STATUS.md.
Prepared: 2026-10-05. Native baseline: `e401175` on `codex/operation-jump`.
Project: `D:\Projects\Prompt-Modifier-v2`.
User's portable installation: `E:\ComfyUI_windows_portable`.

This document is the implementation contract for subsequent work. It defines changes, dependencies, compatibility boundaries, validation gates, and recovery checkpoints. Completing a class or rendering a card does not close a milestone: its execution, persistence, error, and cancellation scenarios must also pass.

## 1. Product decisions and scope

1. PromptModifier2 owns the native Windows canvas, high-level nodes, input preparation, workflow orchestration, frame scheduling, project documents, and history.
2. ComfyUI remains a separate Python process that owns its computation graph, model loading, custom nodes, tensors, and GPU execution. Python/PyTorch are not embedded in the C++ process.
3. First integration surface: a native **ComfyUI Workflow** node encapsulating an executable workflow and explicit input/output bindings.
4. Next surface: a workflow provider selectable from **AI Image Editor Node**. Its existing A/B, frame, prompt, mask, and output behavior remains the priority.
5. **Image Editor Modal** is the separate raster editor. It supplies images and masks through the same asset contracts; it does not become the Comfy workflow editor.
6. Full native display of individual Comfy nodes comes after reliable execution of encapsulated workflows. It requires a dynamic node registry and graph compiler, not a new handwritten C++ class for every custom node.
7. Native execution of existing Gemini/Tripo features must continue throughout refactoring. Provider-specific features stay distinguishable: deferred Gemini Batch API and local Comfy frame batches are different mechanisms.
8. Existing character/Pose, video, games, and script deferrals remain in effect. Imported workflows may preserve their unknown data, but the application must not label unsupported modes as working.
9. Operation Jump #2 authorizes implementation and real Qwen workflow execution. Attach to the existing server first; preserve the portable environment and models. Record real-run evidence separately from build and fixture checks.

### First useful release

Import an API workflow, expose its prompt/image/mask/seed parameters, execute it against the user's existing ComfyUI, show task progress, retrieve selected image outputs, integrate them into native history, and save/reopen the configuration in `.pmpx`/`.pmcx`.

The primary acceptance target is now the user's Qwen Image 2.1 image-edit pair in `WorFlows/`: `image_qwen_image_2_1_image_edit.json` and `image_qwen_image_2_1_image_edit_API.json`. The API export has 19 executable nodes and already flattens its nested graph into IDs such as `459:474`; retain these IDs verbatim. The UI export has eight top-level nodes plus nested definitions. Keep both files unchanged and preserve their relationship.

The initial execution path uses the API export directly. A tested UI-to-API importer remains a separate milestone. The two Flux workflows are secondary compatibility targets. A workflow that cannot be lowered faithfully is retained with an actionable diagnostic.

### Operation Jump #2: Qwen-specific acceptance contract

- Existing portable ComfyUI at `E:\ComfyUI_windows_portable` is the execution host; prefer attachment to the already running server at `127.0.0.1:8188`.
- Main output: `461` (`SaveImageAdvanced`); retrieve original image bytes, not the comparison preview at `472`.
- Image A binding: `470.image`; image B binding: `475.image`.
- Direct edit instruction binding: `459:484.on_false`; prompt enhancement switch: `459:484.switch`. Preserve its optional TextGenerate branch and system prompt; do not remove or enable it silently.
- Seed/steps bindings: `459:458.seed` / `459:458.steps`. Preserve exported values for the first reproduction run.
- Model contracts include Qwen diffusion, VAE, Qwen3-VL and optional Qwen3.5 prompt-enhancer CLIP. Validate their literal names against runtime schema.
- Verify nested IDs, dotted dynamic inputs (`images.image_1`, `format.bit_depth`), custom classes and lazy switches without rewriting the graph.
- UI JSON does not contain input image bytes. A successful generation inside ComfyUI is user-reported baseline evidence; a new native-client run needs accessible files or explicitly selected replacements.
- First native-client gate: schema preflight, one real submission, remote completion and byte-preserving original download. This gate is foundational evidence; it does not close native node UI, shared scheduler integration, masks, batching or full migration milestones.

## 2. Verified local baseline and unresolved facts

Machine-readable evidence: [LOCAL_BASELINE.json](D:/Projects/Prompt-Modifier-v2/docs/comfyui/LOCAL_BASELINE.json).

| Observation | Verified offline | Consequence |
|---|---|---|
| Native language/rendering | C++20, Qt 6.8.2, D3D11 | Preserve native rendering and asynchronous network architecture |
| Active project | `D:\Projects\Prompt-Modifier-v2`, baseline `e401175` | Do not edit the previous `-Codex` checkout |
| Comfy source | Commit `e9027f2b3`; version file says `0.38.0` | Re-probe runtime; source metadata alone does not identify a running server |
| Portable Python | `E:\ComfyUI_windows_portable\python_embeded\python.exe` exists | Optional managed launch can reuse this runtime later |
| GPU launcher | Runs embedded Python with `-s ComfyUI\main.py --windows-standalone-build` | No shell reconstruction or dependency installation is needed for basic launch |
| Default endpoint | CLI defaults to `127.0.0.1:8188` | Configurable profile default; connectivity was not tested during planning |
| Local server routes | `/prompt`, `/ws`, upload/view/history/object_info, `/api/jobs/{job_id}`, `/api/jobs/{job_id}/cancel` | Use capability-aware adapter; do not assume all servers expose newer jobs routes |
| Local cancellation | New jobs cancellation uses a targeted atomic running-job check | Prefer this route to legacy/global interruption when verified at runtime |
| Client-supplied ID | `/prompt` accepts canonical UUID `prompt_id` | Useful correlation; no exactly-once or duplicate-submit guarantee was established |
| Qt WebSockets | `D:\Qt\6.8.2\msvc2022_64\lib\cmake\Qt6WebSockets` is absent | Add the matching module before enabling the WebSocket transport; HTTP polling remains a fallback |
| Custom packages | Directories include rgthree, easy-use, Impact, kjnodes, GGUF, LayerStyle and others | Directory presence does not prove successful registration or compatible dependencies |
| `flux_img2img_1_2.json` | UI JSON 0.4, 17 nodes, 20 links | Initial real-world img2img import fixture |
| `flux_img2img_1_3_HighresFix.json` | UI JSON 0.4, 27 nodes, 30 links; two SaveImage nodes | Test multistage execution and explicit selection of multiple outputs |
| Special widgets | Both workflows contain `Power Lora Loader (rgthree)`; its frontend serializes dynamic LoRA objects | `/object_info` alone cannot reconstruct every widget or frontend behavior |

Offline inspection did not execute Python imports, scan model contents, test VRAM, confirm usable model files, start the server, or verify custom-node registration. Those are implementation-time checks. In particular, class names such as `HintImageEnchance` and `SDXL Resolutions (JPS)` must be resolved against runtime definitions, not guessed from package-directory names.

## 3. Current-code findings that drive the refactor

| Existing source | Current limitation | Required direction |
|---|---|---|
| [GeminiClient.h](D:/Projects/Prompt-Modifier-v2/src/services/GeminiClient.h) | Owns `ImageRequest`, which other services include | Move provider-neutral contracts into independent headers |
| [ImageEditorPlan.h](D:/Projects/Prompt-Modifier-v2/src/services/ImageEditorPlan.h) | Includes GeminiClient; plans provider-shaped requests | Keep frame selection/composition pure; compile into provider requests afterward |
| [ImageProcessing.h](D:/Projects/Prompt-Modifier-v2/src/services/ImageProcessing.h) | Also depends on GeminiClient | Depend on image-processing and result-metadata contracts |
| [GraphExecutionEngine.cpp](D:/Projects/Prompt-Modifier-v2/src/services/GraphExecutionEngine.cpp) | Large NodeKind switch, singleton services, QString outputs, captured scenes, one active graph | Extract execution snapshots, handler registry, typed results, run context and cancellation ownership |
| [CanvasWidget.cpp](D:/Projects/Prompt-Modifier-v2/src/canvas/CanvasWidget.cpp) | Direct generation duplicates orchestration and receives service callbacks | UI submits commands through the same application execution service as graph runs |
| [GenerationQueue.h](D:/Projects/Prompt-Modifier-v2/src/services/GenerationQueue.h) | Done callback returns one QString; persisted tasks omit executable request snapshot and remote lifecycle | Preserve scheduler; add typed multi-output results and resumable job journal |
| [BatchImageService.h](D:/Projects/Prompt-Modifier-v2/src/services/BatchImageService.h) | Separate journal/lifecycle; Gemini-specific deferred processing | Integrate presentation/provenance while retaining deferred-provider semantics |
| [NodePort.h](D:/Projects/Prompt-Modifier-v2/src/canvas/NodePort.h) | Fixed enum; broad Any and image/control compatibility | Add explicit semantic descriptors and registered compatibility rules |
| [NodeEntity.h](D:/Projects/Prompt-Modifier-v2/src/canvas/NodeEntity.h) | Provider configuration mixed with generic strings and visual state | Add versioned execution specifications alongside the existing UI entity |
| [SceneSerializer.cpp](D:/Projects/Prompt-Modifier-v2/src/serialization/SceneSerializer.cpp) | Canvas version 3; numeric kinds/types; inline properties; dynamic ports preserved | Add explicit schema migration, unknown-field preservation and workflow/resource records |
| [MainWindow.cpp](D:/Projects/Prompt-Modifier-v2/src/app/MainWindow.cpp) | Tab-result projection and restored task state are tied to existing services | Route all provider results through document identity, node identity and generation token |
| [NodeUiRenderer.cpp](D:/Projects/Prompt-Modifier-v2/src/rendering/NodeUiRenderer.cpp) | Specialized cards and whole-card textures | Dynamic workflow parameters need shared layout/hit testing and selective invalidation |

Do not replace the canvas engine for this integration. Refactor execution below it, then extend its model and UI incrementally. Existing migration gaps remain tracked in [AUDIT_2026-10-05.md](D:/Projects/Prompt-Modifier-v2/docs/operation-jump/AUDIT_2026-10-05.md).

## 4. Intended architecture

```mermaid
flowchart TB
    UI[Native canvas / Image Editor Node / workflow inspector] --> APP[ExecutionService + document result projector]
    APP --> PLAN[Immutable graph and frame plans]
    PLAN --> EXEC[ExecutionHandlerRegistry + GraphRunner]
    EXEC --> Q[TaskScheduler + JobJournal]
    Q --> G[Gemini provider adapter]
    Q --> T[Tripo provider adapter]
    Q --> C[Comfy workflow executor]
    C --> W[HTTP / WebSocket / capability profile]
    W --> SERVER[External ComfyUI process]
    SERVER --> A[Artifact retrieval and managed asset store]
    A --> APP
    Q --> HISTORY[Unified task/history presentation]
```

### Responsibility boundaries

- **Document model:** persisted user configuration and stable identities, independent of server availability.
- **Plan/compiler:** immutable request construction, dependency validation and type checking; no network or GUI mutation.
- **Scheduler:** execution dependencies and resource reservations, not workflow interpretation.
- **Provider executor:** translates a planned task into network interactions and typed events/results.
- **Job journal:** durable request identity, submission/recovery state and artifact records.
- **Result projector:** applies eligible results to the correct document/node; otherwise retains them in history.
- **UI:** edits configuration and displays projections; it does not own the lifetime of a remote job.
- **Comfy backend:** executes its full graph, including custom nodes. The C++ app does not reproduce diffusion or tensor operations.

Suggested new module names below are proposed, not existing implementation. Prefer composition and registries over a deep inheritance hierarchy.

## 5. Shared data contracts

### 5.1 Identities and immutable snapshots

Introduce `WorkspaceId`, `DocumentId`, `NodeInstanceId`, `RunId`, `TaskId`, `GenerationToken`, and provider `RemoteJobId`. Keep frame indices separate from task IDs.

- Numeric EntityId remains useful for canvas lookup, but does not establish identity across projects, deletion/recreation or restarts.
- Persist document/workspace identity so identical tab/node IDs in two projects cannot receive each other's results.
- Snapshot source values, parameter bindings, workflow hash, chosen seed, dependencies and processing policy when Run is pressed.
- Configuration changes afterward affect the next run. They must not mutate the already submitted workflow.
- Results targeting a deleted node go to history. Undo/recreation does not silently attach an old task to a new instance.
- A closed document does not invalidate its server job. Projection waits for a matching document identity or an explicit restore action.

### 5.2 Provider-neutral requests and results

Move `ImageRequest` out of GeminiClient first using a compatibility include/alias; preserve behavior before changing its shape.

Target concepts:

| Contract | Required information |
|---|---|
| `TaskOrigin` | Workspace/document/node/run/token/frame, UI title snapshot |
| `ImageGenerationSpec` | Prompt(s), assets A/B, mask, processing policies, provider selection, capability requirements |
| `EditorFramePlan` | Original frame index, resolved prompt/references, selection/range decision, seed policy |
| `ComfyExecutionSpec` | Server profile, workflow revision, bindings, selected output nodes, compiled API graph |
| `TaskResult` | Named output ports containing typed values, artifact IDs, errors/warnings, provenance |
| `TaskProgress` | Phase, current Comfy node, step value/max, optional preview; overall estimate only when justified |
| `ProviderCapabilities` | Images, masks, multiple references, seed, multiple outputs, cancellation/recovery capabilities |

Do not invent generic parameters that every provider must implement. Keep a versioned provider-specific parameter object, validate it, and expose supported options through capabilities.

### 5.3 Typed port values

Replace semicolon-joined image paths in execution with ordered collections. Windows paths can contain semicolons; sparse frame identity must not depend on string splitting.

Initial value categories: Text, Prompt, ImageAsset, ImageList, MaskAsset, Integer, Decimal, Boolean, JSON, FileAsset and ComfyOpaqueReference. Add ModelAsset/MeshAsset only where an executor actually materializes them.

- Represent type identity with stable strings, cardinality and optional provider namespace.
- Keep old numeric PortDataType IDs readable through a migration table. Never reorder the existing enum values to insert new ones.
- Lists preserve slot/frame indices; absent values are explicit, not empty strings that get compacted.
- Distinguish compatible text roles from image/mask roles. A model handle is not an image file.
- Comfy `MODEL`, `CLIP`, `VAE`, `LATENT`, CONDITIONING and custom types are graph references within a single compiled Comfy region. They are not C++ tensors or arbitrary strings.
- Unknown namespaced types may connect within their owning provider graph when compatible; no implicit conversion to native image/text.
- `Any` requires actual runtime validation; it is not permission to reinterpret every value.
- A bridge/materialization node is required at native/provider boundaries. Reject unavailable conversions before submission.

### 5.4 Assets, masks and metadata

Introduce managed `AssetRef` records with stable ID, content hash, MIME, dimensions, local storage, source, frame and optional remote descriptor. Store original images separately from thumbnails/previews.

- Local/remote server configuration must not change workflow meaning: upload local images rather than relying on identical disk paths.
- Cache uploads by server profile/session plus asset hash and upload policy; invalidate on server restart or missing remote asset.
- Comfy output descriptors retain filename, subfolder, type, producing node and output index. Retrieve through `/view`, then atomically store under app-managed names.
- Workflow output count and multiple SaveImage nodes are explicit: selected final output, intermediate output and image batch are different concepts.
- Normalize masks with a documented convention, dimensions and alignment. Validate conversion against each workflow binding. Do not treat `/upload/mask` as a generic grayscale upload: the installed route combines uploaded alpha with an `original_ref` image.
- Preserve provider/workflow metadata and add PM provenance without discarding the original workflow/prompt metadata.
- Keep previews transient and bounded. Never replace a completed full-resolution artifact with a preview.
- Cancellation interrupts downloads too; a failed download preserves an existing destination and is retryable independently of generation.

## 6. Workflow representation and import/export

Store a `ComfyWorkflowDocument` with explicit version, original UI JSON when available, API graph when available, stable original Comfy node IDs, schema snapshot/hash, source hash, input/output bindings, dependency report and unsupported features.

Never derive execution solely from the positions of UI `widgets_values` without node-specific knowledge. API graphs identify fields by name; UI files can include frontend-only notes, virtual/reroute nodes, bypass modes, widget control entries, dynamic sockets and subgraphs.

### Binding manifest example (proposed PM schema)

```json
{
  "schemaVersion": 1,
  "provider": "comfyui",
  "serverProfileId": "local-comfy",
  "workflowId": "flux-img2img",
  "workflowRevision": "sha256-of-normalized-executable-graph",
  "inputs": [
    {"port": "prompt", "kind": "text", "targets": [{"node": "12", "input": "text"}]},
    {"port": "image_a", "kind": "image", "targets": [{"node": "18", "input": "image"}]},
    {"port": "seed", "kind": "integer", "targets": [{"node": "8", "input": "noise_seed"}]}
  ],
  "outputs": [{"port": "images", "node": "25", "artifactKind": "image", "selection": "all"}]
}
```

IDs above illustrate the contract; they are not the actual IDs in the user's Flux workflows. Resolve target IDs and field names from each imported graph. A binding must support multiple targets, constraints, defaults and explicit precedence between connected input and local parameter.

### Compatibility levels

| Level | Supported behavior | Explicit boundary |
|---|---|---|
| C1 | Run API graph as one workflow node | No automatic reproduction of custom frontend UI |
| C2 | Convert tested UI workflows and expose configured parameters | Unknown conversion requires original API export or a supported adapter |
| C3 | Native proxy display/editing of Comfy nodes and subgraphs | Comfy nodes still execute in their backend |
| C4 | Export preserved Comfy graphs with edits | Both UI and executable data must remain consistent |
| C5 | Export mixed native/Comfy logic | Requires supported lowering, materialized native results, or a later PM Python package |

### Real workflow conversion priorities

1. Preserve the two original files without modifying them; make private test copies and record source hashes.
2. Acquire corresponding API exports through the real Comfy frontend during implementation. Opening the homepage alone does not load a particular workflow; do not rely on an invented URL parameter.
3. Compare normalized graphs and actual image results. Exclude only documented nonsemantic fields from comparisons.
4. Implement standard node widget/link conversion, virtual nodes and bypass handling with deterministic fixtures.
5. Add an adapter for rgthree Power Lora Loader. Its dynamic `lora_*` objects and optional separate model/CLIP strengths must survive conversion and export.
6. Resolve `HintImageEnchance`, `SDXL Resolutions (JPS)` and other custom classes using actual registered definitions and trusted conversion fixtures.
7. Handle UI 1.x/subgraph files as separately versioned formats; retain unsupported files rather than accepting a broken approximation.

`/object_info` supports discovery and basic form generation. It does not prove faithful conversion of custom JavaScript serialization. An absent class is reported by class name; package installation suggestions require verified registry metadata, not guessing from a class name.

## 7. Provider transport and job lifecycle

### Server profile

Persist profile ID/name, endpoint, optional portable-root path, externally-managed versus app-managed mode, timeouts, concurrency policy and capability cache. Default endpoint: `http://127.0.0.1:8188`. The disk path is not the endpoint.

Use Qt Network plus the matching Qt WebSockets module. The latter is absent in the inspected installation. Add it for Qt 6.8.2/MSVC x64 and deploy its runtime; do not upgrade the entire Qt toolchain solely to obtain WebSockets. Keep existing native builds working when Comfy transport is disabled.

### Request sequence

1. Resolve profile and read capability/schema information without submitting work.
2. Preflight workflow classes, required bindings, model selection, asset readability, dimensions and unsupported features.
3. Allocate local job/client IDs and persist the immutable request before the first external mutation.
4. Connect WebSocket before submission where possible; otherwise use bounded history/queue polling.
5. Upload images/masks, retaining the exact filenames returned by the server.
6. Patch a copy of the API graph through validated bindings; validate all required values.
7. Persist submission intent and any planned remote UUID before POST `/prompt`.
8. Persist the accepted remote ID immediately after the server acknowledges it.
9. Correlate events by profile, client and prompt ID. Queue-wide status does not identify completion of a particular task.
10. On execution completion, retrieve selected artifacts and commit them locally.
11. Record terminal task/result state, then project results onto matching native documents and history.

References for the core endpoints and events: [Comfy server routes](https://docs.comfy.org/development/comfyui-server/comms_routes), [Comfy server messages](https://docs.comfy.org/development/comfyui-server/comms_messages), and the installed `E:\ComfyUI_windows_portable\ComfyUI\script_examples\websockets_api_example.py`. `executed` is a UI-output event, not a reliable completion event for every node; use execution-success/completion plus artifact retrieval.

### Durable states

Proposed semantic lifecycle:

```text
Draft -> Validating -> Uploading -> Submitting -> Accepted -> Queued -> Running
                                                          -> Retrieving -> Completed
Failures: Failed / CancelRequested / Cancelled / Reconnecting / Interrupted / SubmissionUnknown
```

Keep transport connectivity separate from remote execution status: losing the socket does not make a server job fail. Persist retry attempt, next attempt, uploaded descriptors, remote IDs, received artifacts, cancel intent and errors. Derive human-facing status labels from these states.

- Retry safe reads/downloads with bounded backoff; respect Retry-After where present.
- Do not blindly retry POST `/prompt` after a response timeout. A client-supplied UUID is correlation, not proof that duplicate submissions are rejected.
- Query the planned ID, queue and history where capabilities allow. If acceptance remains unknown, retain SubmissionUnknown and offer explicit recovery/resubmit later.
- On restart, reconnect/reconcile known jobs; never automatically regenerate lost or ambiguous jobs.
- Distinguish server execution success from failed artifact retrieval. Retry retrieval without executing the graph again.
- Exactly-once local completion is enforced even when socket/poll replies arrive twice or out of order.
- Late success racing cancellation is reconciled with observed server state. Retain valid outputs rather than reporting invented server cancellation.

### Cancellation compatibility

Preferred installed capability: POST `/api/jobs/{job_id}/cancel`. Its source currently targets queued/running jobs and uses an atomic running-job check. Runtime support still needs confirmation.

Fallback: delete only this prompt from `/queue` when queued. For running jobs, use a verified scoped/atomic capability. A legacy targeted `/interrupt` route may differ between releases and should not be assumed race-free. If safe remote cancellation is unavailable, stop local waiting and report that remote execution may continue.

Never clear the shared Comfy queue, use an unscoped global interrupt, unload models globally, or terminate an externally owned server as an ordinary PM task cancellation.

## 8. Implementation milestones and gates

All milestones start unchecked. Execute prerequisites in order; keep a runnable application after each refactoring checkpoint. Make local milestone commits with updated evidence. Broader UI migration can continue alongside preparation, but new provider work must use the shared execution contracts rather than introducing another independent orchestration path.

Operation Jump #2 progress is recorded in [STATUS.md](D:/Projects/Prompt-Modifier-v2/docs/comfyui/STATUS.md). An isolated native HTTP client/runner is used to verify the requested Qwen execution early; it is not a replacement for P02–P05 or the native Workflow node. P00/P01 are verified, P02 and the protocol prototype are in progress. The first real Qwen execution completed and its downloaded original matches the server SHA-256.

The next checkpoint implements shared image dispatch/frame aggregation for direct canvas and graph execution, plus scheduler resource-group limits. P03/P04 remain in progress: immutable planning of the entire graph, shared result projection and the production Comfy scheduler adapter are still required. Eight regression/protocol suites now pass; do not equate the shared facade with completion of every P03 gate.

Subsequent checkpoint: graph node configurations/connections are copied before execution, node-specific runs compile their upstream closure, and Comfy has a shared-scheduler adapter with terminal-evidence cancellation and explicit reattachment. P03/P04 remain partial for deferred dependencies, common typed multi-output history and complete recovery UI. See STATUS.md for tested behavior and the remaining file-byte/asset boundaries.

### P00 — Freeze contracts and establish fixtures

Dependencies: none.

- Refresh native/Comfy source fingerprints and confirm no unrelated working-tree changes.
- Inventory direct generation, graph generation, Batch, history, serializers, output projection and cancellation call sites.
- Capture current frame-planning, sparse index, mask and metadata behavior as a contract inventory.
- Add minimal sanitized API workflows and request/response fixtures; prepare private copies of the two local UI workflows.
- Record runtime schema later without embedding credentials or user prompts in diagnostic reports.

Gate: fixture matrix and explicit preservation requirements exist; baseline build/test evidence is recorded; no model generation is needed for this milestone.

### P01 — Extract provider-neutral image contracts

Dependencies: P00.

- Move request/spec/result metadata from GeminiClient to `src/core/execution/` and `src/core/assets/`.
- Update ImageEditorPlan, ImageProcessing, BatchImageService and callers to include these headers.
- Preserve existing defaults, field semantics and payload builders through temporary compatibility aliases.
- Introduce provider capability descriptors and typed errors without changing visible generation behavior.

Gate: planners and image processing compile without including GeminiClient; existing six suites remain green; Gemini and Tripo behavior is unchanged.

### P02 — Introduce typed values and asset identity

Dependencies: P01.

- Implement `PortValue`, `PortTypeDescriptor`, `AssetRef`, ordered image/mask collections and compatibility registry.
- Preserve numeric legacy type mappings; add lossless boundary adapters while existing code migrates.
- Replace semicolon collections in the graph execution path first, then direct generation/history boundaries.
- Add managed artifact import/write/lookup, full-size/preview separation and explicit mask transforms.
- Keep CPU file/image operations off latency-sensitive UI paths where measurements justify workers.

Gate: a path containing a semicolon, a sparse A/B list, a mask and multiple named outputs survive execution/serialization contracts; incompatible model/image links are rejected before network work.

### P03 — Unify execution below CanvasWidget

Dependencies: P01; typed outputs use P02.

- Create `ExecutionService`, `ExecutionHandlerRegistry`, immutable `GraphSnapshot`, `GraphPlan`, `RunContext` and `ResultProjector`.
- Move Image Editor direct/graph orchestration into one reusable handler using ImageEditorPlan.
- Register current native handlers through adapters; remove provider dispatch from the growing NodeKind switch incrementally.
- Stop capturing mutable scene references as the lifetime owner of tasks.
- Add run-selected-node/upstream-closure semantics and whole-canvas mode; validate cycles and missing dependencies before dispatch.
- Maintain stable port IDs and run-version/generation-token checks during transition.

Gate: direct and graph editor execution produce identical frame plans; cancelling a run cannot affect a different run; switching/closing/replacing a scene cannot redirect its results.

### P04 — Separate scheduling from durable remote jobs

Dependencies: P02–P03.

- Keep the existing scheduler behind a compatibility facade while introducing named results, origin records and dependency completion.
- Add `JobJournal` persistence and request snapshots; migrate legacy task/history files without renumbering TaskState values.
- Introduce endpoint/resource-group admission: initially one active Comfy prompt per server profile, independent of Gemini concurrency.
- Reserve dependency execution once; fan-out consumers reuse results rather than repeating upstream generation.
- Integrate local tasks and deferred Batch presentation while preserving their distinct lifecycle handlers.
- Add partial-result policy: dependent tasks wait for required artifacts; optional/failed frames are never silently compacted.

Gate: restart and duplicate callback fixtures produce one local terminal event/result; old history remains readable; unaccepted/unknown tasks are never automatically resubmitted.

### P05 — Versioned documents and workflow records

Dependencies: P02–P04 contracts.

- Add persisted workspace/document/node-instance identity and a workflow registry or resource section.
- Define the next canvas/project schema explicitly; keep readers for native version 3 and legacy React imports.
- Append Comfy node kinds or use stable string kind IDs through a migration; never insert into existing persisted numeric enum positions.
- Store workflow/binding/schema revisions and preserve unknown JSON fields.
- Store local profile references separately from portable workflow configuration; unavailable profiles produce an offline configuration state.
- Preserve assets/workflows during copy/paste, duplicate, Undo/Redo, tab clone, save-as and project relocation.
- Use atomic saves with validation-before-replacement; document forward-version behavior and backups.

Gate: old projects open unchanged; a configured offline Comfy node and all bindings survive save/reopen/duplicate/undo; copying between projects cannot cross-wire task identity.

### P06 — Comfy client, discovery and protocol fixtures

Dependencies: P04–P05; compatible Qt WebSockets availability.

- Implement injectable endpoint/QNetwork transport and isolated test configuration.
- Add profile/capability discovery, `/object_info` cache and model-choice validation.
- Implement upload, prompt submit, queue/history/jobs lookup, correlated WebSocket events, polling fallback and artifact retrieval.
- Add cancellation strategy selection and durable ambiguous-submission handling.
- Cache definitions per profile/schema revision; reconnect after runtime changes without reinterpreting saved values silently.
- Decode binary preview envelopes only for recognized protocol variants; unsupported preview data may be skipped while final retrieval continues.

Gate: local mock HTTP/WebSocket suite covers happy path, validation errors, disconnect/reconnect, cached execution, omitted node events, cancellation, unknown submission and partial download; no real GPU is required.

### P07 — Native ComfyUI Workflow node: minimum release

Dependencies: P03–P06.

- Register node kind/factory/dock/context-menu/search; create a layout shared by render and hit testing.
- Add API workflow import, original JSON preservation, binding editor and selected output-node editor.
- Add native controls for strings, booleans, enums and numeric values; support 64-bit seed values without lossy JSON/double conversion.
- Show profile, workflow name/revision, readiness/dependency diagnostics, Run/Stop, phase progress, current step and final image count.
- Integrate text/image/mask inputs and image-list outputs with existing native nodes.
- Add open-original-in-Comfy action with a truthful manual import/re-export workflow; do not imply automatic browser synchronization.
- Add project persistence, task/history integration and offline editing.

Gate: minimal API txt2img/img2img fixtures run through the native node and retrieve the correct outputs; save/reopen restores configuration. A live local generation is performed only at this end-to-end gate, not on every edit.

### P08 — UI JSON conversion and the user's Flux workflows

Dependencies: P06–P07.

- Implement version-detected UI parsing without overwriting the original JSON.
- Lower known widget values, links, bypass/virtual nodes and output selections using runtime definitions plus explicit conversion adapters.
- Support rgthree dynamic LoRA widgets and preserve inactive LoRAs and separate strengths.
- Diagnose exact missing classes/models without automatically installing packages.
- Compare conversion against real frontend API exports and execute the two supplied workflows in controlled fixtures.
- Highres Fix retains two samplers, both decoded stages, and user-chosen SaveImage outputs.

Gate: the two originals survive import/export; converted executable graphs match trusted API exports semantically; expected images/stages are produced, or each unsupported feature is identified rather than silently dropped.

### P09 — AI Image Editor Node provider support

Dependencies: P01–P07; P08 for UI-only templates.

- Add provider/workflow selection to the Image Editor Node settings and native card without changing raster-modal ownership.
- Map A/B, per-frame prompts, mask, seed and processing policies through an explicit workflow manifest.
- Declare workflow support for multiple references, mask, negative prompt and outpaint; reject or disable unsupported features.
- Separate pre-processing, provider computation and post-processing so aspect fitting/crop/mask alignment are applied once.
- Preserve selected/range indices, frame output slots, thumbnails, history, retry selection and generation tokens.
- Preserve current Gemini choices and distinguish its deferred Batch toggle from local Comfy frame processing.

Gate: the same selected frame plan can be dispatched to either provider; unsupported options yield visible diagnostics; successful Comfy outputs do not overwrite source images or shift sparse frame numbering.

### P10 — Batch, resume and shared-server robustness

Dependencies: P04, P06–P09.

- Expand a PM batch into immutable workflow instances with recorded per-frame seed policy.
- Add local admission window/backpressure; avoid filling the shared Comfy queue with all frames at once.
- Add recoverable progress, targeted cancel selected/all-owned tasks, failed-frame retry and partial output retention.
- Reconcile jobs after PM restart, socket loss, Comfy restart and history clearing.
- Retain foreign jobs as server status only; never claim their ownership or cancel them.
- Make saved history restore workflow revision, effective parameters and local artifacts, not mutable template defaults.

Gate: mock crash/race matrix passes; a small real three-frame batch retains order and partial results; cancelling PM work leaves a separately queued foreign task untouched.

### P11 — Dynamic native proxy nodes and nested workflow editing

Dependencies: P02–P08; MVP lifecycle stable.

- Add `ComfyNodeDefinition`, widget descriptors, class registry and `ComfyProxyNode` data model.
- Render forms/ports generically; share layout, keyboard navigation, native text fields and Undo commands with canvas infrastructure.
- Preserve original Comfy IDs, output slot indices, namespaced types and unsupported extension payloads.
- Allow workflow group expansion in a nested canvas with breadcrumbs and a stable external interface.
- Keep unknown special widgets visible as unsupported/opaque configuration with original data intact.
- Bound schema, card and preview caches; invalidate only on relevant revisions and never perform synchronous network discovery while painting.

Gate: editing supported proxy parameters changes the compiled API graph deterministically; collapsing/reopening preserves wiring; large imported graphs remain responsive under DPI/zoom/selection changes.

### P12 — Mixed graph compilation and round-trip export

Dependencies: P03, P05, P11.

- Partition execution into native steps and compatible Comfy regions. Compile each connected Comfy region into an executable backend graph.
- Insert explicit materialization barriers for image/text/mask exchange; avoid separate API requests for each tensor-producing Comfy node.
- Preserve Comfy graph structure and UI metadata when exporting supported edits.
- Export mixed graphs as: pure supported lowering, materialized native inputs plus a Comfy graph, or an explicit unsupported report.
- Scope a future `ComfyUI-PromptModifier` Python package separately if full runnable mixed export is required; it is not needed for the first integration release.

Gate: exported Comfy-only graphs reopen in the real frontend and execute; unsupported native logic is never exported as misleading placeholder nodes.

### P13 — Packaging, performance and release acceptance

Dependencies: P07–P10 for initial release; P11–P12 for expanded compatibility release.

- Deploy Qt Network/WebSockets dependencies through the existing native build path.
- Validate clean-machine startup with and without Comfy support/server availability.
- Bound upload/output/preview/cache sizes and stream large artifacts instead of storing duplicate full images in memory.
- Verify D3D11 previews use PM's renderer/cache and keep inference VRAM in the external process; D3D11 rendering does not accelerate PyTorch inference automatically.
- Complete profile settings, actionable error messages, localization, keyboard access and UI screenshot checks.
- Publish actual supported formats/classes/conversion features and known limitations in a compatibility matrix.

Gate: consolidated protocol, document, queue and workspace suites pass; chosen live workflow cases and UI scenarios are recorded; no stage is marked complete solely because compilation passed.

### P14 — Optional managed portable process

Dependencies: P06–P07; not required for the first release.

- Attach to an already running server first. Record external ownership and never terminate it on application exit.
- For app-managed mode, use QProcess with the exact embedded Python executable, explicit argument list and portable root as working directory. Suppress an unnecessary console window; stream stdout/stderr into bounded logs.
- Reuse verified `--windows-standalone-build`, endpoint/port and `--disable-auto-launch` arguments. Preserve user-selected GPU options rather than inferring hardware settings from folder names.
- Poll readiness with a deadline; handle port conflicts and an existing different server explicitly.
- Stop only an owned process when requested, after reconciling its active tasks. Avoid broad process-name kills.
- Do not auto-update ComfyUI, custom nodes or models. Installation/update management is a separate feature requiring its own contract.

Gate: external attach, owned launch, readiness failure, port conflict and owned shutdown scenarios pass without modifying the portable installation.

## 9. Proposed file/module map

Paths in this section are proposed relative to `D:\Projects\Prompt-Modifier-v2`.

```text
src/core/execution/
  ExecutionTypes.{h,cpp}       # identities, specs, capabilities, errors and progress
  PortValue.{h,cpp}            # typed values and collection semantics
  GraphPlan.{h,cpp}            # immutable nodes/dependencies/regions
src/core/assets/
  AssetRef.h
  AssetStore.{h,cpp}           # atomic originals, metadata, lookup and GC
src/services/execution/
  ExecutionService.{h,cpp}
  ExecutionHandlerRegistry.{h,cpp}
  GraphRunner.{h,cpp}
  TaskScheduler.{h,cpp}        # existing GenerationQueue facade during migration
  JobJournal.{h,cpp}
  ResultProjector.{h,cpp}
  ImageEditorExecutor.{h,cpp}
src/services/providers/
  GeminiExecutionAdapter.{h,cpp}
  TripoExecutionAdapter.{h,cpp}
src/services/comfy/
  ComfyServerProfile.h
  ComfyCapabilities.{h,cpp}
  ComfyClient.{h,cpp}
  ComfySchemaRegistry.{h,cpp}
  ComfyWorkflowDocument.{h,cpp}
  ComfyWorkflowImporter.{h,cpp}
  ComfyWorkflowCompiler.{h,cpp}
  ComfyWorkflowExecutor.{h,cpp}
  ComfyArtifactTransfer.{h,cpp}
  ComfyProcessManager.{h,cpp}  # optional P14
  conversion/                # versioned/explicit custom-widget adapters
src/app/
  ComfyConnectionSettings.{h,cpp}
  ComfyWorkflowInspector.{h,cpp}
src/canvas/
  ComfyWorkflowNodeLayout.{h,cpp}
  DynamicNodeDefinition.{h,cpp} # P11
tests/
  ExecutionContractsTests.cpp
  ComfyProtocolTests.cpp
  ComfyWorkflowContractsTests.cpp
  fixtures/comfy/             # sanitized JSON/event/schema/conversion fixtures
docs/comfyui/
  IMPLEMENTATION_PLAN.md
  LOCAL_BASELINE.json
  STATUS.md                   # created when implementation starts
  COMPATIBILITY.md            # tested formats/classes/workflows
```

Do not move files merely to match this tree. Introduce each boundary when its milestone needs it, keep compatibility includes until callers migrate, and remove obsolete facades after regression gates pass.

## 10. Verification matrix

| Scenario | Required assertion |
|---|---|
| Existing Gemini/direct/editor/Tripo paths | Request semantics and prior editor behavior remain intact |
| Unknown provider/type/schema field | Preserved offline; executable support is explicit |
| Workflow import failure | Current document/configuration remains unchanged |
| Missing class or model | Named diagnostic before execution; no fake package inference |
| UI dynamic widget | No positional guess that drops its semantics |
| Multiple outputs and sparse frames | Producer/output/frame identity preserved |
| Large seed values | Exact uint64/string representation survives JSON/editor/export |
| Duplicate/out-of-order events | One terminal event; results not duplicated or regressed |
| Fully cached workflow | Completes even without expected intermediate progress events |
| Disconnected/restarted server | Reconcile known task; no accidental regeneration |
| Submit timeout after acceptance | SubmissionUnknown/recovery, not automatic duplicate POST |
| Cancel during validation/upload/queue/run/download | Correct local and observed remote states; no foreign job affected |
| Success racing cancellation | Retain valid artifacts and truthful observed outcome |
| Retrieval failure after computation | Retry retrieval without rerunning inference |
| Tab/project/node replacement | No late writes into another instance; orphan results remain in history |
| Undo/redo and copy/paste | Workflow resources, bindings, typed ports and identities handled correctly |
| Mask conversion | Dimensions/polarity/alpha verified against known workflow output |
| Batch partial failure | Original indices remain; retries target failed frames only |
| Profile/schema change | Revalidate bindings; never silently remap a stored parameter |
| GPU/VRAM sharing | Admission policy respected; render previews bounded; no unsolicited model unload |

Run consolidated automated checks at milestone boundaries, not after every small edit. Use a local HTTP/WebSocket fixture server for most protocol cases. Real GPU runs belong at P07/P08/P10 release gates, using small batches and recorded parameters. Planning itself needs documentation checks only.

## 11. Compatibility, stability and operational details

- Preserve `.pmpx` workspace and `.pmcx` canvas extensions; do not overload legacy React `.PMP/.PMC` with new native semantics.
- Snapshot a workflow revision per task; template updates require explicit rebind/validation for the next run.
- Definitions fetched from a server are data. Do not execute its custom frontend JavaScript in the native app to generate forms.
- Keep remote profiles configurable without copying API credentials into project/workflow JSON or logs. Do not forward Gemini/Tripo credentials to ComfyUI.
- Native HTTP/WebSocket access does not require enabling browser CORS globally. Keep loopback defaults for local portable mode.
- Server-side model names are references to the configured server environment, not portable filesystem paths to copy into a PM project.
- Project export may bundle workflow JSON and user assets; do not copy checkpoints/LoRAs automatically. Record model requirements and locate them through the server.
- Asset cleanup uses reference tracking across projects, history and active jobs; never delete server files owned by unrelated clients.
- Large runtime schemas should be cached/queried incrementally where supported; network callbacks must not block painting or text editing.
- Pure form rendering is feasible from schema data; full arbitrary custom-node UI compatibility remains an explicitly tested feature list.

## 12. Milestone tracking and recovery protocol

Use one record per milestone containing: status, commit, source baseline, implemented contracts, verification evidence, remaining limitations and next actionable task. Planned states: NotStarted, InProgress, Verified, BlockedWithReason; no vague Done label for a partial compatibility layer.

Suggested local commit sequence:

1. `Comfy preparation: extract provider-neutral image contracts` (P01)
2. `Comfy preparation: typed values and managed artifacts` (P02)
3. `Comfy preparation: unify editor and graph execution` (P03)
4. `Comfy preparation: durable jobs and document schemas` (P04–P05)
5. `Comfy integration: transport, discovery and protocol fixtures` (P06)
6. `Comfy integration: native workflow node and API execution` (P07)
7. `Comfy integration: Flux UI import and rgthree adapters` (P08)
8. `Comfy integration: Image Editor provider and recoverable batches` (P09–P10)
9. `Comfy integration: native proxy graphs and round-trip export` (P11–P12)
10. Separate release/optional managed-process checkpoints (P13–P14).

On interruption, inspect Git and `docs/comfyui/STATUS.md`, refresh local/runtime fingerprints, resume the first unverified gate and run only the checks appropriate to new changes or unresolved failures. Do not restart completed refactors or assume that the old source snapshot still matches the portable installation.

### Immediate next implementation slice

P00 inventory/fixtures followed by P01 provider-neutral image-contract extraction. This first code slice must leave existing image generation unchanged and remove Gemini header coupling from ImageEditorPlan and ImageProcessing. It does not require launching ComfyUI or modifying its installation.

## 13. Sources and interpretation

- Existing application code and audit linked above are the authority for the current native baseline.
- Installed Comfy `server.py`, `comfyui_version.py`, `comfy/cli_args.py`, rgthree Python/JavaScript sources and the two workflow JSON files were inspected read-only; their hashes/inventory are recorded in LOCAL_BASELINE.json.
- [Comfy self-hosted routes](https://docs.comfy.org/development/comfyui-server/comms_routes) and [execution messages](https://docs.comfy.org/development/comfyui-server/comms_messages) support the transport baseline. Newer local jobs/cancellation observations come from installed source and require runtime probing.
- [Official Comfy CLI JSON workflow support](https://github.com/Comfy-Org/comfy-cli/blob/main/docs/json-output.md) confirms API/UI format distinction and conversion as a separate client-side operation; it does not certify arbitrary custom-widget parity in this app.
- [Qt WebSockets module](https://doc.qt.io/qt-6/qtwebsockets-index.html) describes the intended transport library. Use the module matching the project's actual Qt 6.8.2 toolchain rather than the newest documentation version.
- The [shared discussion](https://chatgpt.com/share/6ac30050-57dc-83ed-a3df-8652198ad10b) supplied the product direction. All module names, milestones and contracts in this document are proposed design decisions, not claims that Comfy support is already implemented.
