# Operation Jump #3 — execution checkpoint

**Latest slice:** native Gemini Chat conversation model, in-node UI, layout standardization, and service (2026-10-05) [Milestones R01/R03].

- Added native multi-turn conversation data model `Core::Chat::ChatNodeState`, `ChatMessage`, `ChatAttachment`, and `ChatPersona` with full JSON serialization and legacy React `.PMP`/`.PMC` schema parity.
- Standardized layout in `NodeLayout`: eliminated full-card text field overlap on `NodeKind::GeminiChat`. The in-node editor is confined to `chat_input` in the bottom composer box. Persona tabs, model toggle, message history, and action buttons remain directly interactable.
- Implemented rich in-node Direct3D/QPainter rendering:
  - Top sub-header with 6 persona tabs (General, Friend, Prompt, Script, YouTube, Developer) with active pill highlighting.
  - Model toggle switch (⚡Flash vs ⭐Pro) with visual mode indicator.
  - Scrollable chat message list: user bubbles (right-aligned, emerald accent), assistant bubbles (left-aligned, slate background, border, markdown ```prompt``` code block card, and clickable/viewable grounding source chips).
  - Mouse wheel scrolling on chat message list with smooth offset clamping.
  - Composer box: auto-sizing text area with action buttons for Paste (images & text from clipboard), Attach file, Google Search grounding toggle, and Send button with typing indicator.
- Interactive handling in `CanvasWidget`:
  - Hit-testing for persona tabs, model switch, paste from clipboard, file attachment dialog, search toggle, send button, and text focus.
  - Enter without Shift emits `submitRequested`, flushing composer text and triggering turn dispatch; Shift+Enter inserts newline.
- Implemented `Services::GeminiChatService` for multi-turn REST generation:
  - Assembles system instructions per persona, turn history with role mapping (`user`/`model`), multimodal image attachments as `inlineData`, and Google Search tools when enabled.
  - Parses assistant response, extracts ````prompt ... ```` code blocks into `lastPrompt`, and extracts web grounding metadata.
- Updated `GraphExecutionEngine`:
  - Replaced legacy single-string `enhancePrompt` call with `GeminiChatService` multi-turn turn execution.
  - Pulls upstream query text from `in_query` if composer input is empty, appends user & assistant turns to persistent history, and outputs latest prompt / response to `out_response`.
- Updated test suites:
  - `ImageContractTests`: added verification for 6 personas, prompt block extraction, `ChatNodeState` serialization round-trip, `GeminiChatService` payload assembly, mock response parsing, `NodeFactory` geometry (400x640, emerald header), layout bounds, and scene serialization.
  - `InNodeTextEditorTests`: added verification for `chat_input` geometry confinement, in-node editing, typing, and Enter submit signal.
- All 8 of 8 test suites pass (100%).

**Next:** complete remaining non-image node migrations according to [NODE_RECOVERY_PLAN.md](../migration/node-recovery/NODE_RECOVERY_PLAN.md) (R04: Prompt Processor & Sanitizer, R05: Translator, R06: Image Analyzer). Deferred nodes (Character/Pose, Video, Screenplay, Games) remain explicitly out of scope.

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
| R01 | Node layout standardization: Comfy and GeminiChat text-field overlaps repaired; composer/in-node bounds applied |
| R02 | Endpoint/profile selection, shared validation, basic window-independent projection, busy/cancel lifecycle, and multipart uploads implemented |
| R03 | Gemini Chat native conversation model, multi-turn service, personas, and rich in-node card interface completed |
| R04–R12 | In progress; next milestones are Prompt Processor & Sanitizer (R04), Translator (R05), Image Analyzer (R06) |
| D01–D04 | Deferred character/Pose, video, screenplay and games; do not count as complete |

Next: implement Milestone R04 (Prompt Processor & Prompt Sanitizer native card, dual input/rules layout, and execution service) and Milestone R05 (Translator native card, target language dropdown, translation service). Keep working ImageEditor, ImageOutput, ComfyWorkflow, and GeminiChat paths intact. Do not claim deferred nodes as complete.

## Resume instructions

Read this checkpoint and the new plan, inspect current Git/files, then continue the uploader slice. Run one consolidated verification after the coherent slice and commit locally. Never close the user's running application to overwrite its executable; use the separate verified build. Do not change Comfy installation/models or submit paid cloud jobs just to obtain green tests.
