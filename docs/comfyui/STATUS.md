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
| P03 unified execution | NotStarted | Direct canvas and graph orchestration still need an immutable shared execution service |
| P04 scheduling / durable jobs | InProgress, isolated prototype | Comfy client journal exists; common scheduler integration and profile/resource admission are not done |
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
4. Complete P02 typed port registry / original asset ownership, then P03 shared immutable execution and P04 scheduler adapter before building the native Workflow node. Current graph runtime propagates typed text/images; other value kinds are reserved contracts, not yet executing native ports.
5. Keep deferred character/Pose, video, games and scripts outside this operation.

See IMPLEMENTATION_PLAN.md for the complete gates and RUNNER.md for executable verification commands.
