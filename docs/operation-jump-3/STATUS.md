# Operation Jump #3 — execution checkpoint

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
