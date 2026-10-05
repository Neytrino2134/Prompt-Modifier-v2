# Operation Jump #2 — preservation contracts and implementation inventory

Baseline: native `e401175`; planning commit `38dfba2`. Date: 2026-10-05.

## Execution entry points

| Source | Existing responsibility | Refactoring contract |
|---|---|---|
| `CanvasWidget.cpp` | Direct Image Output / Image Editor execution, scene projection and task IDs | Move orchestration below UI in P03; retain command/undo and origin-token handling |
| `GraphExecutionEngine.cpp` | Topological graph order, input propagation, service calls and continuation | Preserve cycle rejection before submission, weak scene lifetime and run-version guards |
| `ImageEditorPlan.{h,cpp}` | Shared A/B input and sparse frame planning | Remain provider-independent and deterministic; direct/graph paths must call the same planner |
| `GeminiClient.{h,cpp}` | Gemini payload, key, request and queue integration | Keep provider logic here; common request lives in core/execution |
| `BatchImageService.{h,cpp}` | Deferred Gemini requests, remote job lifecycle and history | Preserve provider-specific submission/recovery; do not reinterpret as Comfy local batch |
| `GenerationQueue.{h,cpp}` | Admission, owned cancellation and native history | Preserve numeric persisted states; introduce durable remote jobs below scheduler rather than putting Comfy POST in UI |
| `MainWindow.cpp` | Document/node/token result routing, history and workspace restoration | Preserve delivery to origin or orphan history; never attach late results to a reused node ID |
| `SceneSerializer.cpp` | Canvas v3, numeric node/port IDs, legacy React import | No renumbering during core contract extraction; workflow-aware document version is P05 |

## Image Editor preservation matrix

- Image A and Image B retain their distinct roles; frame references are ordered and may have empty slots.
- Frame selection is zero-based internally and one-based in UI; retain output ranges and checked frames.
- A single A input broadcasts where current planner permits it; missing sparse A slots are not compacted.
- Per-frame prompts retain indices and precedence; direct prompt and upstream text retain existing combination behavior.
- Sequential prompt editing, A/B combinations and frame count are independent settings.
- Selection masks remain separate from reference images and are associated with the source image/frame. Do not attach a stale mask to a different frame.
- Fit/crop/outpaint, prompt metadata, frame metadata and downstream original-image use retain their existing behavior.
- Download, auto-insert and autosave remain independent actions. A thumbnail must never become an execution input or export original.
- Existing Gemini model/aspect/resolution defaults remain unchanged by provider extraction.
- Existing fourteen-reference limit belongs to current editor/provider behavior; Comfy bindings advertise their own capacity instead of silently truncating.
- One graph/editor cancellation terminates the entire owned frame set exactly once; scene destruction or a new run invalidates old callbacks.
- AI Image Editor means the node. The modal is a separate raster editor; no workflow implementation is hidden there.

## Comfy workflow contracts

- API JSON is executable; UI JSON retains layout and nested definitions. Do not send the UI document to `/prompt`.
- Preserve colon-separated nested IDs, dotted custom input names and exported seed values.
- Explicit literal bindings cannot accidentally replace a link. Reject missing nodes/inputs and cyclic or dangling dependencies before submission.
- The Qwen pair is primary; Flux and rgthree importer parity remain subsequent gates.
- Qwen output node `461` emits image descriptors. Node `472` is comparison UI and is not the primary result.
- No automatic retry of an ambiguous `/prompt` acknowledgement. Resume means lookup/retrieval of the same UUID, never another POST.
- Cancel only locally journalled owned IDs using confirmed targeted routes. Do not clear the shared queue or interrupt arbitrary jobs.
- Journal the endpoint, executable graph, selected output IDs, remote correlation, lifecycle and named original artifacts.
- Remote filenames are query descriptors; local artifact paths are content-derived. Save original bytes atomically.
- Failures in submission, execution and retrieval remain distinguishable. A completed generation with a failed download can be retrieved again.

## Verification fixtures

`tests/ComfyProtocolTests.cpp` covers real Qwen API parsing, UI-format rejection, nested/dotted identifiers, literal bindings, cycles, scoped cancellation, all selected outputs, original bytes, artifact identity, completed restart, unknown acknowledgements and corrupt-journal preservation.

`tests/ImageContractTests.cpp` retains the existing editor/frame/document tests and adds actual image graph routing through an Any reroute with a semicolon in the filename. This checks execution behavior rather than a mirrored helper implementation.

The six previous CTest suites are the regression baseline. Comfy protocol adds the seventh. No real GPU workflow is registered as an automatic CTest: it is a separately recorded acceptance run against the user's server.
