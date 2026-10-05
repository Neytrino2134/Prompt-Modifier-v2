# Operation Jump #3 — execution checkpoint

**Latest slice:** original uploads and named multioutput delivery (2026-10-05). This section supersedes the first slice's missing-uploader statements below; R02 remains partial.

- Added immutable original snapshots before queue admission, explicit A/B roles and a separate mask. Connected roles replace their local stored role; collections require one explicit binding per image. Native inspector exposes original file + target node/input rows for A, B and mask. Bindings persist as `comfy_image_bindings`; array bindings are supported in the contract, while inspector rows currently expose one image per role.
- Added multipart `/upload/image` using the installed `E:\ComfyUI_windows_portable\ComfyUI\server.py` contract. Uploads preserve PNG/JPEG/WebP/GIF original bytes, use content-derived names and never overwrite existing server files. Returned input descriptors are validated before binding. No thumbnails or implicit mask conversion. Masks require a dedicated filename loader and the workflow's own explicit channel semantics.
- Preflight checks literal targets, collisions between roles/prompt and installed input definitions via `/object_info`. A filename STRING or upload-enabled enumeration is accepted. This is not general validation of every custom-node input/link/model in the workflow.
- Upload abort/error prevents prompt submission. A completed upload left on the server after a later abort is retained; automatic deletion of server inputs is not implemented. Remote generation cancellation still uses owned-job confirmation.
- Added ImageResult / submitResult and provider-specific original snapshot hooks. Existing single-output callbacks and Gemini frame submission remain compatible. All Comfy originals and named artifact metadata now flow through provider → service → queue journal/history → native node. Both paths and artifact metadata survive queue restart.
- Graph `out_image` is the primary original; `out_images` is the whole ordered collection. Full collection ports retain AssetRef identity when available. Native node stores `comfy_outputs` / `comfy_artifacts`; inspector can select each output for full-size preview/export without replacing the primary graph output. Shared HistoryModal still displays a primary preview per task; a multioutput history browser remains pending.
- Tests added for multipart original byte identity, three distinct role uploads/bindings, immutable input bytes after file mutation, mask channel preservation, all-output provenance/history restart, upload cancellation/failure without POST prompt, connected A overriding stale local A, and separate primary/collection port propagation.
- Release and all eight suites passed in the consolidated verification. No real Qwen generation: `http://127.0.0.1:8188/system_stats` was unavailable in this session. The existing Comfy installation/models and running user app were not changed. Runtime Qwen and visual acceptance remain open.

**Next:** shared node registry/layout and the actual Gemini Chat conversation model/service/in-node UI (R01/R03); complete Comfy recovery/profile UI and run Qwen with A/B original uploads when the server is available. Generic outpainting, UI JSON conversion, undoable inspector configuration, full document result ownership and the remaining nodes remain incomplete. Do not report all node migration as finished.

Date: 2026-10-05. Checkout: `D:\Projects\Prompt-Modifier-v2`. Existing Git history and branch `codex/operation-jump` retained. Scope and requirements: [node recovery plan](../migration/node-recovery/NODE_RECOVERY_PLAN.md). No full-parity claim.

## First implementation slice: Comfy routing and lifecycle

Completed in this slice:

- ComfyWorkflow::prepare builds and validates requests for both GraphExecutionEngine and ComfyWorkflowModal. API graph, endpoint, output IDs and external prompt literal binding are checked together. PreviewImage autodetection matches both paths.
- External prompt mode without a valid target no longer silently uses the workflow prompt. New Comfy nodes explicitly default to internal prompt with an empty content field instead of submitting descriptive placeholder text.
- ImageExecutionService resolves logical providers before capturing queued work. ComfyProfileRegistry normalizes endpoints and assigns stable SHA256 profile/resource IDs, isolated journals and originals directories. Existing localhost journals retain the `comfy-local` directory. Switching UI endpoint never retargets a live client or an already queued request.
- Test Connection and execution share endpoint normalization and HTTP(S) policy. Query/fragment/userinfo endpoints are rejected with an explicit error; authentication profiles are not implemented.
- NodeLayout no longer declares a catch-all body text field for ComfyWorkflow. Specialized buttons/previews are not covered by that field.
- Inspector owner is document/node identity when opened from CanvasWidget. Standalone inspectors use a persisted node origin identity. Callbacks project to the node independently of window lifetime, guarded by weak origin and generation token. This is a compatibility step, not the final document result projector.
- Closing/reopening the inspector reattaches busy UI by queue ownership. Run remains locked while an owned task is queued/running/cancelling. Stop retains task identity until terminal confirmation; synchronous queued cancellation cannot overwrite the terminal badge with Stopping.
- Graph and inspector retain supplied local/upstream references in ImageRequest. Because uploader/bindings are still missing, the provider rejects them explicitly before POST; it does not generate while silently ignoring supplied images/masks.

## Verification

Release built with `tools/build-native.ps1 -BuildDirectory build-jump2 -Test`. All eight suites passed, 5.69 seconds. Build location: `D:\Projects\Prompt-Modifier-v2\build-jump2\PromptModifier2.exe`. Existing build-jump instance and run.bat were not changed.

New tests cover two independent HTTP fixture endpoints, immutable queued endpoint/prompt snapshots, isolated task resources/original caches, canonical profile reuse, invalid endpoint/no fallback, explicit unsupported-reference failure, PreviewImage outputs, invalid external prompt, graph A/B reference preservation, inspector cancellation confirmation, node projection without Apply, closed/reopened inspector ownership, and absence of the overlapping body field. No GPU generation or paid API request was made. These tests are not full visual acceptance.

## Remaining work / next slice

| Plan block | Current state |
|---|---|
| R00 | Audit and baseline committed before implementation |
| R01 | Comfy text-field overlap repaired; shared node registry, all-node codecs/presenters/action ledger still pending |
| R02 | Endpoint/profile selection, shared validation, basic window-independent projection and busy/cancel lifecycle implemented; milestone remains partial |
| R03–R12 | Not completed; unchanged partial native implementations remain as recorded in audit |
| D01–D04 | Deferred character/Pose, video, screenplay and games; do not count as complete |

Next: implement original-image uploader and role-specific A/B/mask graph bindings, including preflight validation against installed object_info. Retain role identity instead of flattening references; connected roles override their stored local role deliberately. Upload cancellation must never submit the prompt afterwards. Introduce typed named multioutput results through provider → shared service → node ports/history, then run Qwen against the installed server with authorized fixture images.

After that slice: shared node definition registry/layout and GeminiChat typed conversation service + actual in-node header/messages/composer. Keep working ImageEditor/ImageOutput paths intact. Do not implement chat by calling enhancePrompt or treat a separate modal as node UI parity.

Still missing in R02: durable recovery controls and profile enumeration/resume UI, full document-level result projection when origins/documents are deleted, undoable inspector settings, installed-node input capability validation, UI-export conversion, typed multiple results/history and visual acceptance. Existing Comfy adapter still returns its first output through legacy Done. Existing remote journal recovery remains explicit; no automatic duplicate POST.

## Resume instructions

Read this checkpoint and the new plan, inspect current Git/files, then continue the uploader slice. Run one consolidated verification after the coherent slice and commit locally. Never close the user's running application to overwrite its executable; use the separate verified build. Do not change Comfy installation/models or submit paid cloud jobs just to obtain green tests.
