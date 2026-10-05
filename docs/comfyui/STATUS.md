# Operation Jump #2 — checkpoint

Date: 2026-10-05. Active checkout: `D:\Projects\Prompt-Modifier-v2`, branch `codex/operation-jump`.

## Current scope

Implement the Comfy preparation plan, with the paired Qwen Image 2.1 image-edit exports as primary acceptance target. AI Image Editor is the node, not the modal. The portable server is already running; attach to it without changing models or its environment.

## Milestone status

| Milestone | Status | Evidence / remaining work |
|---|---|---|
| P00 contracts / fixtures | Verified | CONTRACT_INVENTORY.md, unchanged user workflow pair, binding manifest, protocol scenarios and regression baseline |
| P01 provider-neutral image request | Verified at initial checkpoint | Request/capabilities/error types in core; planner/processing/Batch headers no longer include GeminiClient; previous 6 suites plus Comfy protocol passed |
| P02 typed values / assets | InProgress | Core PortValue and original-byte AssetStore; graph image collections no longer use semicolon delimiters; native persisted port-type registry, reference tracking and broader history/direct boundary migration remain |
| P03 unified execution | InProgress; image dispatch/frame lifecycle verified | Canvas and graph Image Output/Editor share ImageExecutionService, immutable queued requests and frame aggregation. Full graph snapshot, upstream closure, deferred dependencies and centralized result projection remain |
| P04 scheduling / durable jobs | InProgress | Scheduler now persists provider/resource identity and independent resource concurrency. Comfy journal remains isolated; production adapter and cancellation acknowledgement/recovery integration remain |
| P05 workflow documents | NotStarted | Existing native/React documents are preserved; workflow-aware schema is pending |
| P06 Comfy transport | InProgress | HTTP submit/history/view/scoped cancellation, discovery probe, multi-output retrieval and protocol fixtures; WebSockets/uploader/full error contracts pending |
| P07 workflow node | NotStarted | Command-line runner exists for transport acceptance; native node and canvas UI are pending |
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
