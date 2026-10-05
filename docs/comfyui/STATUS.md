# Operation Jump #2 — checkpoint

**Latest verified repair:** AI Image Editor and Image Output now prepare executable workflows and A/B/mask bindings through the shared Comfy builder. Release build and all 8 suites pass; live node-planner Qwen acceptance passed (928 x 928 PNG, original SHA256 equality). Versioned queue request recipes and all-original history actions are implemented; full remote recovery/UI parity remains open. See [current checkpoint](../operation-jump-3/STATUS.md).

**Previous Jump #3 update:** original A/B/mask uploader, installed filename-input preflight, typed multioutput delivery and queue/history persistence are implemented and covered by protocol/graph fixtures. [Details and limitations](../operation-jump-3/STATUS.md). The local server was unavailable for a real Qwen run; recovery UI, full node parity and runtime/visual acceptance remain open. Older missing-uploader notes below are historical.

**Continued in Operation Jump #3:** [execution checkpoint](../operation-jump-3/STATUS.md). Selected endpoint execution, common prompt/output validation, Comfy text-field overlap and inspector cancellation/window lifetime were repaired in the first slice. Upload A/B/mask, all-output projection, full recovery UI and node parity remain incomplete.

**Node audit override (2026-10-05):** [actual node state](../migration/node-recovery/AUDIT_RU.md) and [recovery plan](../migration/node-recovery/NODE_RECOVERY_PLAN.md) supersede any implication of full node parity. Comfy card/inspector exists after `41c9e11`, but selected endpoint execution, A/B/mask upload, complete multioutput projection, shared layout and modal cancellation/recovery ownership remain incomplete. Passing client protocol tests do not establish node UI parity.

Date: 2026-10-05. Active checkout: `D:\Projects\Prompt-Modifier-v2`, branch `codex/operation-jump`.

## Current scope

Implement the Comfy preparation plan, with the paired Qwen Image 2.1 image-edit exports as primary acceptance target. AI Image Editor is the node, not the modal. The portable server is already running; attach to it without changing models or its environment.

## Milestone status

| Milestone | Status | Evidence / remaining work |
|---|---|---|
| P00 contracts / fixtures | Verified | CONTRACT_INVENTORY.md, unchanged user workflow pair, binding manifest, protocol scenarios and regression baseline |
| P01 provider-neutral image request | Verified at initial checkpoint | Request/capabilities/error types in core; planner/processing/Batch headers no longer include GeminiClient; previous 6 suites plus Comfy protocol passed |
| P02 typed values / assets | InProgress | Core PortValue and original-byte AssetStore; graph image collections no longer use semicolon delimiters; native persisted port-type registry, reference tracking and broader history/direct boundary migration remain |
| P03 unified execution | InProgress; graph configuration snapshot/target closure verified | All node configurations and connections captured before execution; node runs use target + upstream closure; shared image dispatch and origin-instance checks. Deferred dependencies and centralized result projection remain |
| P04 scheduling / durable jobs | InProgress; Comfy adapter verified with protocol fixtures | Comfy registered in common execution service; deferred cancellation retains GPU slot until terminal evidence; resume without POST; restart admission guard. Recovery UI, durable queued request reconstruction and typed common multi-output history remain |
| P05 workflow documents | NotStarted | Existing native/React documents are preserved; workflow-aware schema is pending |
| P06 Comfy transport | InProgress | HTTP submit/history/view/scoped cancellation, discovery probe, multi-output retrieval and protocol fixtures; WebSockets/uploader/full error contracts pending |
| P07 workflow node | Verified | Native ComfyWorkflow node with factory/ports/properties, UI card renderer, inspector modal (endpoint test, API JSON import/validation, output node auto-detect, prompt binding, run/stop, preview), canvas context menu & double-click, bottom dock & search overlay, GraphExecutionEngine handler, React import & native serialization roundtrip |
| P08 UI JSON conversion | NotStarted | API export executes directly; original nested UI data retained; no generic UI conversion claimed |
| P09 AI Image Editor provider | NotStarted | Qwen binding manifest ready; frame/provider binding and UI pending |
| P10 batches / recovery | NotStarted | Per-job resume prototype only; multi-frame queue/parallel limits and restart batch tests pending |
| P11 proxy nodes | NotStarted | Dynamic forms/nested canvas pending |
| P12 mixed compilation / export | NotStarted | Pending |
| P13 release / performance | NotStarted | Pending |
| P14 optional process manager | NotStarted | Existing server attachment sufficient for current tests |

Transport work is an isolated protocol prototype supporting the user's requested real run. It does not waive P02–P05 prerequisites for the production canvas integration.

## Current verification

- Initial provider extraction + HTTP protocol checkpoint: Release and 7/7 CTest passed in `build-jump2`.
- Final graph/asset checkpoint: Release and all 7/7 CTest suites passed. A new test verifies semicolon filenames, Any reroutes and replacement of stale image collections; AssetStore identity and named outputs are covered in the Comfy protocol suite.
- Existing copied `build-verified` points at the old checkout; fresh `build-jump2` avoids that cache conflict.
- Live ComfyUI 0.38.0 responds; every Qwen API class and all four referenced model names are registered/available.
- Original workflow preflight correctly refused missing `portrait_model_denim.png` / `clothing_light_blue_denim_shirt.png` before submission.
- User authorized any test images. Native runner submitted the test copy once, remote UUID `a2679865-0980-468c-9847-1083f0520f79`. Server execution completed, the client retrieved node `461` and finished successfully.
- Result: `build-jump2/qwen-live/7d63fd61b2559fc7502ef09bf44c85ee4cd5aa7669121a933159486c6e5ece7b.png`, 1024×1024. SHA-256 matches the original server output byte-for-byte. Visual inspection confirms the two-input edit/composition produced an image.
- Runtime evidence and the server descriptor are recorded in RUNTIME_BASELINE.json. Full graphs/prompts stay in the ignored private live-run journal.
- Planning/Qwen contract commit: `ecd273c`. The code checkpoint follows this record in Git; consult `git log` for its exact hash.

## Recovery / next work

1. Read Git state and this file; never assume a protocol prototype means native node UI is complete.
2. Check `build-jump2/qwen-live/jobs.json` and the same remote UUID before submitting anything again. For ambiguous/paused/retrieval-failed jobs use `--resume`, not `--run`.
3. Real Qwen completion/retrieval and the final 7-suite regression gates are closed for the isolated protocol prototype; do not repeat GPU generation unless new changes require it.
4. Complete P02 typed port registry / original asset ownership and P03 full graph planning; integrate the P04 Comfy scheduler adapter before building the native Workflow node. Current graph runtime propagates typed text/images; other value kinds are reserved contracts, not yet executing native ports.
5. Keep deferred character/Pose, video, games and scripts outside this operation.

See IMPLEMENTATION_PLAN.md for the complete gates and RUNNER.md for executable verification commands.

## Shared image execution checkpoint (2026-10-05)

- `ImageExecutionService` owns provider lookup, request normalization, queue admission and frame-group completion. Requests and provider handlers are copied at submission; queued work cannot drift when UI settings or registry entries change.
- Editor frame/plan contracts moved into `core/execution/ImageExecutionPlan.h`, independent of canvas entities and networking. The dedicated execution suite links only Qt Core.
- Direct canvas and graph Image Output/Editor use this service; Gemini `submitImage` is a compatibility facade. Existing Gemini transport and deferred Batch semantics remain intact.
- Frame completion/failure/cancellation totals are computed centrally. Duplicate/late replies cannot complete a group twice; cancelling a frame set handles queued and running work.
- Scheduler persists provider/resource identity and per-resource concurrency without renumbering legacy states or changing the existing global limit. A blocked local-GPU group does not block independent cloud admission. This is a preparation feature; Comfy is not registered as a production image provider yet.
- Generation token/document owner now reach single-output queue journals too. Direct callbacks check the token; graph callbacks additionally check scene lifetime and the original node instance, preventing attachment to a replacement node with the same ID.
- Graph input connections are ordered by connection ID, matching direct editor collection order.
- Release and all **8/8 CTest suites** passed, including shared-image execution and actual graph node-replacement tests. The existing successful Qwen GPU run was not repeated because this slice changes the scheduler/common native execution, not the Comfy transport.

Next concrete slice: full immutable graph snapshot/origin projection and the Comfy-to-common-scheduler adapter. Preserve the distinction between local stop and acknowledged remote cancellation; do not wire a remote cancel into the old immediate-cancel callback without handling acknowledgement and retained remote ownership.

## Graph snapshot / Comfy queue adapter checkpoint (2026-10-05)

- Graph configuration and connection copies are taken before any async node starts. UI edits to later nodes or disconnecting a link cannot change the active run. Derived upstream values are applied to a temporary execution configuration, not the saved snapshot.
- Starting a chain from a node now passes its ID and computes the incoming dependency closure; unrelated unsupported nodes and unrelated branches are excluded. Full-canvas execution retains its explicit whole-graph behavior. Dangling dependencies/cycles fail before submission.
- Origin-instance validation applies to asynchronous text/image projection; closing the canvas no longer leaves a raw widget pointer in its chain completion callback.
- `ComfyImageProvider` is registered as `comfy-local` in the shared service with resource group `comfy-local-gpu`, loopback endpoint and an application-data journal/originals directory. Other profiles can be constructed with explicit ComfyOptions. No server starts or model changes occur during registration.
- Requests carry an explicit API `workflow`, selected `outputNodes`, and optional literal `promptBinding` or `useWorkflowPrompt`; `resumeJobId` reattaches an existing journalled job without POST. Owner/token/frame are persisted in the remote journal before submission.
- `TaskState::Cancelling` is appended after all legacy states. Queued/local cancellation retains existing behavior; an active Comfy cancellation keeps its queue/resource slot until the owned task is confirmed absent from running/pending queues or interrupted in history. An accepted interrupt request alone is not terminal evidence.
- If completion wins the cancellation race, the original is retrieved and the task truthfully completes. Rejected cancellation exposes a recovery signal and retains monitoring; no global queue mutation/interrupt fallback exists.
- Ambiguous acknowledgements or paused monitoring retain remote ownership and the active resource slot. After restart, unresolved journal entries prevent fresh submissions until explicitly reattached. Existing jobs are never blindly resubmitted.
- The image frame compatibility callback projects the first original; every named artifact remains in the Comfy journal. A Workflow node will need typed multi-output projection/history rather than semicolon strings.
- Local image/mask/outpaint inputs currently produce an explicit unsupported-binding error in this adapter. Upload/binding and AI Image Editor UI are still pending; references are never silently dropped.
- Release and **8/8 CTest suites** passed. New scenarios cover graph edits/disconnection during execution, target-only closure, cancellation before transport starts, deferred cancellation with a still-running remote job, adapter output/origin metadata, restart admission guard and uncertain submission recovery without another POST. These are HTTP fixtures; the earlier real Qwen run remains separate GPU evidence.

Remaining boundaries: external file bytes are not yet snapshotted just because a path/configuration is copied; managed asset ownership/reference tracking is P02. Common queue restart currently marks work Interrupted; recovery is explicit via the adapter and has no final UI yet. Deferred Gemini Batch dependencies, universal result projection and workspace workflow schema remain open.

## Native ComfyUI Workflow node & Inspector checkpoint (2026-10-05)

- **Node Entity & Factory:** Appended `NodeKind::ComfyWorkflow` with default ports (`in_prompt`, `in_image_a`, `in_image_b`, `in_mask`, `out_image`, `out_images`), default properties (`comfy_server_url`, `comfy_workflow_name`, `comfy_workflow_json`, `comfy_output_nodes`, `comfy_prompt_binding_node`, `comfy_prompt_binding_input`, `comfy_use_workflow_prompt`, `comfy_status`), and distinct emerald/teal header styling.
- **ComfyWorkflowModal Dialog:** Interactive modal inspector supporting live server connectivity testing (`/system_stats`), opening in default browser, API JSON workflow importing (`QFileDialog`) with validation against `ComfyWorkflow::validate` and node class inspection, automatic SaveImage node detection, configurable prompt sockets/bindings or internal prompt preservation, Run/Stop controls wired to `ImageExecutionService`/`GenerationQueue`, and full output preview viewer with save-as and inspector options.
- **Canvas Rendering & Interactions:** `NodeUiRenderer` renders the `ComfyWorkflow` node card with workflow title bar, status pill (Idle / Running / Ready / Error), central preview thumbnail, and quick Run/Inspect buttons. Canvas handles double-clicking to open the modal, direct card button hit-testing, and context menu ("⚡ ComfyUI Workflow").
- **Integration Points:** Added to `BottomNodeDock` under AI Tools, added to `QuickSearchOverlay`, mapped `"COMFY_WORKFLOW"` in React canvas import (`SceneSerializer::importReactCanvas`), and verified native `.pmpx`/`.pmcx` property and port persistence roundtrip.
- **Graph Execution:** `GraphExecutionEngine` executes `ComfyWorkflow` by submitting an `ImageRequest` with `provider = "comfy-local"` and `providerOptions` containing the workflow JSON, output nodes, and prompt binding, updating node state and output ports upon completion.
- **Verification:** Release build succeeds cleanly; all **8 of 8 CTest suites** pass, including new contract tests covering factory creation, modal instantiation, serialization roundtrip, and React import.

Next concrete slice: P08 (UI JSON conversion for workflow imports) / P09 (AI Image Editor node provider integration with Qwen image-edit bindings).
