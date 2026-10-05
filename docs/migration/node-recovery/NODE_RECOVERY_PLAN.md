# Native Node Recovery and Complete Parity Plan

Execution started as **Operation Jump #3**. Current implementation evidence and remaining work: [checkpoint](../../operation-jump-3/STATUS.md). The first Comfy routing/lifecycle slice is verified; R01/R02 remain partial and no node receives full parity from this slice.

Date: 2026-10-05. Workspace: `D:\Projects\Prompt-Modifier-v2`. Source: the React/Electron folder within this workspace. Baseline: `41c9e11`. This plan supersedes completion claims for node migration in older plans/status documents. Those documents remain useful as requirements, not as completion evidence.

## Objective and scope

Deliver the actual React node interfaces and behaviors in the C++/Qt/D3D11 node application, with Gemini, ComfyUI and Tripo behind explicit provider contracts. A header, ports, editable content, serializer, or successful HTTP call is insufficient. Each node must preserve its user actions, durable state, input/output semantics and observable results.

Active scope: text, image input/output/editor, chat, processing/analysis/translation, sequences, notes/references, reroute, data reader, Comfy workflows, 3D generation/viewer/preparation/batch, queue/history/assets/documents. Character/Pose, video playback/editing, screenplay and games remain deferred under the user's earlier scope restriction. They stay in the inventory and receive a concrete future implementation block, not a completed mark. Image sequences remain active; screenplay-specific integrations are deferred.

AI Image Editor means `ImageEditorNode.tsx`. `ImageEditorModal.tsx` is a separate raster editor. Do not use a modal implementation as evidence that the node UI is complete. Inspector windows may expose advanced configuration, but normal node editing, sending, generating and viewing must work in the node itself.

## Evidence and status discipline

Use `AUDIT_RU.md` for the actual starting state and `SOURCE_INVENTORY.json` for source actions, components, hashes and creation routes. No node currently has a full parity acceptance record from this audit. Do not copy old 'implemented' labels into new milestones without evidence.

Track every node through independent columns: identity/creation, model, ports, renderer/layout, input/actions, executor/provider, durable state/import, history/queue, tests, visual acceptance. Values: missing, skeleton, partial, verified, deferred, blocked with reason. A green column cannot imply green neighboring columns.

Create a requirements ledger per node with stable IDs:

`node / React file + symbol / source behavior / UI control + region / state fields + defaults / input-output handle / C++ model + command + executor / acceptance case / evidence / remaining gap`.

Enumerate all extracted handlers, callbacks and nested components from SOURCE_INVENTORY. Inspect their implementations and provider hooks; do not treat regex inventories as a final semantic specification. Reconcile with docs/migration/NODE_PARITY_RU.md, SOURCE_CONTRACTS.md and ACCEPTANCE_RU.md, then add newly found requirements. No handler disappears without implemented/deferred/obsolete-with-source-evidence disposition. Screenshots in `ScreenShots UI Nodes` supplement source; source behavior and user corrections have priority.

## Architecture required before scaling the UI

1. **NodeDefinition registry**: stable string type ID and schema version, existing numeric kind retained for old native documents, title/category, creation defaults, ports, canvas presenter, controller and executor. Dock/search/context/main menu/catalog consume one registry. Separate node presets from subgraph templates; a group template must create all nodes/edges atomically with undo.
2. **Typed node models**: separate config, user content, view state and execution state. Use per-node structures/JSON codecs rather than a monolithic content string and ad-hoc properties. Keep compatibility adapters during staged migration; preserve unknown fields and original imported envelopes. Do not overwrite prompts, system roles or message lists with generated output.
3. **Shared layout and actions**: presenters produce named regions for drawing and hit-testing; controllers consume those regions. NodeTextController edits only declared text fields using the existing seamless in-node engine. No catch-all full-body editor on previews/buttons/chat message lists. Common controls: select, toggle, button, scrolling list, image grid and progress badge; domain-specific layouts remain distinct.
4. **Domain execution**: GraphExecutionEngine dispatches through executor registry, not growing conditionals. Separate TextProcessingRequest, ChatRequest, ImageRequest, Model3DRequest and local transforms. Comfy is an image/workflow provider, not a replacement for Gemini text conversations. Capability checks expose unsupported operations before submission.
5. **Results by port**: NodeExecutionResult contains named typed values and artifacts: text, structured analysis, prompt sequence, image collection, model3D and render. Preserve ordering, frame IDs, origin, metadata and original bytes. Propagate by `(nodeId, outputPortId)`, not one fallback value for every port.
6. **Execution ownership**: document ID + stable node ID + invocation token + frame/pack + provider profile + remote job ID. Snapshot configuration, connections and referenced original assets before submission. Late results must validate origin/token; deleted nodes and closed tabs are explicit outcomes. A document-level projector and history store own results, independent of inspector lifetime.
7. **Scheduler and recovery**: reuse GenerationQueue resource groups and confirmed cancellation. Typed dependency completion, batch-deferred results, queued/running/cancelling/uncertain/recovery states, persistent recipes and explicit reattachment. No automatic duplicate POST after ambiguous acceptance.
8. **Assets and D3D11**: content-addressed originals and thumbnails with separate ownership; bounded decode/cache and texture lifetime, dirty-region/model version invalidation, lazy thumbnails, device loss handling. Every edit/export/provider/3D input uses original pixels, never a thumbnail. Heavy decode, crop, ZIP and mesh parsing outside UI thread.

Do this incrementally. Preserve working ImageEditor/ImageOutput behaviors with compatibility facades; avoid a complete rewrite before delivering a real node slice.

## Implementation milestones

### R00 — Truthful baseline and creation routes (this audit)

Record all React and native kinds, component-only additions, deferred scope and missing UI/execution. Correct misleading dock labels and MiniGames routing. Link this plan from current status/parity documents. Keep old migration specifications as requirements. Build once for this correction block; do not claim runtime parity.

Done when every creation entry can be traced to an intentional type/preset and every generic implementation is explicitly identified. Remaining registry consolidation is R01, not completed by label edits.

### R01 — Registry, schemas, action ledger and shared node controls

Implement NodeDefinition and typed codecs; unify dock/search/menu/catalog IDs. Establish one layout source for drawing, fields and hit-testing. Remove default content editing for specialized previews. Introduce per-node action commands for undo/redo and durable user settings. Add explicit missing/deferred indicators and help text; never market unsupported aliases as completed features.

Acceptance: create each type from every available route and inspect its kind, defaults, ports and presenter; intentional presets are distinguished. Buttons remain clickable and text stays in its field at zoom/DPI extremes. Native enum numbering remains compatible. Group templates create complete subgraphs or are labeled single-node presets.

### R02 — Repair existing Comfy node wiring before adding more UI

Make server profiles first-class. Test Connection, Run, queue resource group, journal, resume and downloads use the same selected endpoint. Normalize endpoints and isolate journals per server/profile. Reject unknown/mismatched profiles, rather than silently executing on localhost.

Introduce explicit bindings for prompt, Image A, Image B and mask. Obtain original assets from upstream named ports, upload using the installed Comfy API, bind the returned filenames to validated graph literals. Validate node IDs including colon/dotted IDs, input type and target existence against installed object_info. UI-export JSON and API-export JSON remain distinct; offer an honest conversion/error path, never submit UI JSON as executable prompt.

Centralize output autodetection and workflow validation between modal/node/executor. Return all named outputs with deterministic node/index ordering; out_image selects primary, out_images contains the whole collection. Preserve original dimensions/bytes. Require a valid external binding when external mode is selected; internal mode is explicit.

Replace modal-local lifecycle with document/node-owned execution and shared projection. Keep Stop in Cancelling until terminal evidence, retain task ID, disable conflicting runs, surface uncertain submission/recovery, guard closed/deleted origins. Inspector edits commit through commands; preview buttons cannot invoke a full-node text field. Support durable recovery UI without creating duplicates.

Acceptance: Qwen API workflow with any two authorized fixture images, external prompt and named outputs; changed server test/execute agreement; upload failure/cancellation; multiple outputs; close inspector and still project results; reopen project and reattach without POST; no global interruption of unrelated Comfy jobs. Mock protocol fixtures first, one real installed-model end-to-end run at the end of the complete slice.

### R03 — First complete non-image node: Gemini Chat

Port ChatNodeState, ChatHeader, ChatMessageList, ChatInput and CHAT_STYLES. Native model: ordered messages with stable IDs/roles/content, currentInput, style/system instructions, model, useSearch, attachments with MIME/original asset refs and per-request status. Support legacy attachment → attachments migration and source model alias migration through a provider-specific versioned mapping.

Implement dedicated ChatService using actual conversation history, system instructions and multimodal contents. Keep chat transport separate from enhancePrompt. Support model/style/search settings, paste text/image, multiple image/TXT/PDF/JSON attachments with validation, removal, image preview, send/busy/error/cancel, copy and rendered message content. Implement message-list affordances found in nested components; do not invent unsupported branching or streaming requirements from search descriptions. Select latest assistant response for out_response; keep connected query/context semantics explicit and deterministic.

Acceptance: two messages retain conversational context; sender text is never replaced by reply; attachment bytes reach service; persisted conversation survives native save/reopen and React import; failed send is retryable without duplicating history; disabled search/provider capability is explained; list scroll and composer edits work inside the node. Source-driven fixtures + one manual interaction sequence; actual API validation only if configured.

### R04 — Text and processing family

Port TextInput, PromptProcessor, PromptAnalyzer, PromptSanitizer, ImageAnalyzer and Translator controls/actions exactly as described in the per-node table below. Add request builders, separate source/result state, structured analysis models, and capability-aware model/settings controls. Shared copy/paste/library/buttons can reuse controls; layout/state are per-node.

Acceptance: every handler in each node's ledger has a working control and produces the documented result; source text survives generation; structured sections are editable where React permits; inputs and outputs independently serialize and propagate. No analyzer or translator is a single generic content field.

### R05 — DataReader, Note/references and reroute

DataReader reads connected data according to React onReadData/getUpstream semantics; local TXT/JSON/CSV loading remains an explicit additional mode. Typed text/images/media projections, selected image, dimensions and file-list UI. Port MediaViewer file/URL/relink, audio playback/volume/seek, markers save/load and visualizer; video playback remains deferred. Note has note/reference tabs, style, images/captions/reorder/remove/shuffle/undo and detach. Reroute preserves any supported typed value and port identity, handles rewiring and cycles.

Acceptance: heterogeneous connected values display correctly; all originals and captions persist; shuffle undo restores order; reroute does not turn image/model collections into text or lose named outputs.

### R06 — Prompt sequences and image sequences

Introduce PromptSequence with stable scene/prompt/frame IDs and original/modified text. Port both source and modified lists, per-entry edit/reorder/delete, add scene/prompt, style and scene context toggles, move modified → source, character name metadata without activating deferred character generators. Keep source editing actions scoped to the actual source node.

ImageSequenceGenerator consumes that structure, supports concept/source controls, selected frames, frame prompts/aspect filtering, gallery/refresh/edit/detach to AI editor/download selected/all and explicit partial-failure semantics. Implement generation concurrency/dependencies in scheduler, not timers in UI. Screenplay/video-specific outputs stay deferred and labeled.

Acceptance: order and stable identity survive reordering/save/restart; modified/source lists differ correctly; 3-frame run, cancel and retry one failed frame preserve completed frames; downstream receives ordered originals and prompt provenance.

### R07 — AI Image Editor node parity and provider selection

Preserve the existing manually developed native editor. Reconcile every ImageEditorNode handler and nested pane/control against actual CanvasWidget actions. Implement missing controls rather than redirecting users to the raster modal. A/B collections, reorder/replace/remove/move-to-B, detach/paste, selected/range/all, frame prompt delete/move/source editing/sync, resize panes, input/output note export, sequence combination and sequential-edit dependencies, masks/outpainting/aspect/autocrop must all have ledger entries.

Choose Gemini or Comfy profile per compatible operation. Comfy workflow bindings define supported image roles/mask/outpaint; expose unsupported capabilities clearly and preserve user settings when switching providers. Keep library, queue, history, Batch mode, PNG metadata, originals and ZIP flows distinct. Batch server retrieval, auto-insertion and autosave are independent behaviors.

Acceptance: screenshot comparison for both named editor screenshots; representative A/B single and sequence workflows, prompt synchronization, semantic edits/masks, undo settings, cancellation/dependencies, per-frame retry and downstream originals. No modal renderer counts as node acceptance.

### R08 — Image Input, Image Output and ImageViewer parity

Complete ImageInput full/crop/frames/grid/batch panels with individual settings, include-original, grid border/custom divisions, per-file settings apply/reset, selected crop/frame, upload/paste/drop, preview, ZIP and send-to-note. Local transformations remain provider-independent. Persist all settings and selected state without silently clamping to old 64-frame UI assumptions.

ImageOutput exposes source/custom prompt, model/quality/output format/size/resolution/aspect settings, generate/busy/cancel, full preview, copy/export/ratio expand, queue/Batch/history controls and provider selection where supported. Use a provider-specific settings codec and declared capabilities; don't send Gemini fields to Comfy unconditionally.

ImageViewer has explicit source/current selection/gallery semantics; unconnected owned images must still produce outputs. Common viewport control can be shared with image previews; opening a modal is an additional action.

Acceptance: pixel dimensions and full-size hashes for crop/grid/export/provider inputs; input ranges/individual settings survive save; output options change request or encode output as intended; history restore uses original assets. Verify downstream and clipboard/file exports separately.

### R09 — 3D generation node and actual 3D viewer

Port ThreeDGenerationNode inline single/multiview slots, upload/drop/clear, model version, texture/PBR/quality/alignment/quad/face/seeds, prompt, generate/cancel, progress/error, preview/rendered/settings tabs and GLB copy/export. Keep Tripo endpoint contract versioned; never guess fallbacks for POST. Durable tasks and reattachment belong to Model3D execution, not to dialog lifetime.

Implement ThreeDViewer capability as a new versioned native type or an explicit registered mode; choose and document one stable identity before persistence. Port model/file metadata, file/URL/connected loading, bake-and-disconnect, orbit/pan/zoom/reset, rotation speed, environment/exposure/shadows/background/wireframe, animation selection/play, unload and snapshot. Native GLB rendering on D3D11 with bounded loading/cache and safe invalid-model diagnostics; external viewer remains an option.

Acceptance: single/four-view requests preserve view order and settings; model output is Model3D (not Image); render is a separate image port. Local sample GLB shows actual embedded viewport, camera/background/animation and exported snapshot; save/reopen preserves settings and asset ownership. Real cloud generation is distinct from protocol fixtures.

### R10 — BatchPrepare and 3D batch execution

Implement stable model/types for BatchPreparePack, grid config, inputImages/slicedImages, activeViews/mutedViews, packs/activePackId and progress. Port four columns/header from React. Actions: upload/paste/bake upstream, slice one/all, presets/custom dividers/border, autoassign, explicit single view, swaps/rotate/flip/mute/clear, asset basename, save/select/delete/duplicate/enable packs, select all/none/invert/range, ZIP one/all, start/stop 3D batch.

Map enabled packs to immutable Tripo requests with front/left/back/right identities, independent task/progress/model/render/error per pack. Bound concurrency and retry failed packs without redoing successes. ZIP output layout and names follow React export code; write an explicit folder contract. Persist packs/results/remote IDs and interrupted state. Append new native enum values only; legacy mode envelopes must become this model without loss.

Acceptance: slice fixture → four assigned views → two selected packs → mocked batch with one failure → retry failed only → correct ZIP originals/names → reopen/resume. One real small cloud batch is separate acceptance when enabled. Do not replace 3D batch with Gemini Batch API: those are separate systems.

### R11 — Common queue, history, batch and document completion

Complete durable typed history with request snapshot, provider/profile/workflow, timestamps, origin/frame/pack, named artifact refs and error. Search/filter/restore/copy/download/delete/clear, original asset references and thumbnail cache cleanup. Queue shows correct node/tab/frame and server states; cancellation and retry use declared provider policy. Gemini Batch retains retrieve/auto-insert/autosave independence, partial matching, import/list/retry/chunking and restart recovery.

All per-node schema states round-trip in .pmpx/.pmcx; React .pmp/.pmc import maps messages/sequences/packs/references/3D views and output handles semantically. Unknown fields and deferred-node payloads survive round-trip with explicit warnings. Handle aliases cannot silently remap a multioutput to the first port. Atomic save, autosave/backups, undo/redo/duplicate/paste cover the new models and subgraphs.

Acceptance: mixed-node project round-trip, legacy import with attachments/collections, close/reopen recovery, stale callbacks after delete/replace/tab close, corrupt/missing asset diagnostics and cache cleanup without deleting owned originals.

### R12 — Consolidated visual and performance acceptance

Provide a reproducible acceptance canvas per node family and saved fixture projects. Compare React and native normal/busy/error/empty/populated/collapsed/selected states, font and content size, scroll and hit regions at 100/125/150/200% DPI and representative canvas zooms. Include Gemini Chat example from the reported screenshot, but compare against actual React chat, not its native placeholder.

Run one consolidated Release build/test after each coherent family, then manual end-to-end checks and provider tests appropriate to that family. Existing eight tests cover useful contracts, not all React interactions. Add meaningful behavior tests for missing capabilities and rendering/hit-region agreement; don't write assertion-only mirrors of factories as parity proof.

Measure actual large-graph interaction, idle CPU, decoded memory, GPU textures, node thumbnails and device-loss recovery. Use measured baselines/budgets rather than inventing FPS guarantees. Record executable absolute path, Git commit and build configuration; eliminate ambiguous stale-build launcher selection before final delivery.

## Per-node action requirements

Every row inherits persistence/import, undo where applicable, port semantics, correct state/error/cancel behavior, text-in-node interaction, and visual acceptance. Exact defaults remain sourced from current React state parsers/types and nested modules.

| Node | Required UI and actions beyond present C++ implementation | Milestone |
|---|---|---|
| TextInput | Library/random-word actions, recording start/stop/cancel and audio meter/transcription if active source supports it; copy/paste and editor semantics; provider-free text output | R04 |
| PromptProcessor | Input/output/instructions, model, creative/technical modifiers, enhance, editable result, paste/random/copy/library save | R04 |
| PromptAnalyzer | Structured prompt sections, characters, soft prompt, analysis progress, edit/copy/save and source field preservation | R04 |
| PromptSanitizer | Read-only result, Sanitize action, pending/disabled/error/retry; upstream text vs result distinct | R04 |
| ImageAnalyzer | File/paste/drop/source preview/copy/clear, prompt/vision analysis, structured sections, chain analysis/save library | R04 |
| Translator | Source/result + source/target language settings, translate, image context, paste/clear input and image preview | R04 |
| GeminiChat | Header style/model/search; messages and composer; attachment/paste/preview; actual conversation context, send/error/cancel; copy/render actions from message list | R03 |
| DataReader | Connected-data read button, text/images/media selection/file list/dimensions; explicit local file mode separate from React behavior | R05 |
| Note | Note/reference tabs/style, image add/reorder/captions/remove, detach, shuffle/undo, markdown behavior from NoteTab | R05 |
| RerouteDot | Type-preserving relay, direction/control behavior from source, reconnect/delete/undo and cycle diagnostics | R05 |
| PromptSequenceEditor | Source/modified prompt lists, scenes, add/remove/reorder/start/end/edit, move modified to source/all, style/scene context and identity | R06 |
| ImageSequenceGenerator | Concepts/source/gallery controls, generate and per-frame states, select/filter/download/expand, clear image/text separately, edit source/detach to editor | R06 |
| ImageEditor node | A/B/output panes and all enumerated source handlers, masks/semantic transforms/sequence prompts/library/ZIP/provider settings, normal operation inline | R07 |
| ImageInput | All full/crop/grid/frames/batch state and per-item controls, custom divisions/borders, originals/ranges/files, note/ZIP/preview actions | R08 |
| ImageOutput | Prompt/model/quality/format/size/aspect controls, provider-aware generation, full output preview/copy/export/history/Batch states | R08 |
| ImageViewer | Native extension: source gallery/current selection/preview/output originals, import/paste/drop/export and viewport | R08 |
| MediaViewer | Actual React file/URL/relink/markers/media controls, audio player/seek/volume/visualizer; video playback deferred explicitly | R05 + deferred |
| ComfyWorkflow | Endpoint/profile, API/UI import distinction, graph validation, parameter + A/B/mask upload bindings, all outputs, progress/cancel/recovery and document projection | R02 |
| ThreeDGeneration | Single/four views/settings/status inline, actual Tripo request, separate model/render outputs, durable jobs and export | R09 |
| ThreeDViewer | Additional source component: viewport/source/bake/camera/environment/animation/snapshot/fullscreen/unload | R09 |
| BatchPrepare | Additional source component: four columns/grid/slots/packs/selection/ZIP/Tripo batch lifecycle and recovery | R10 |
| CharacterCard | Deferred: card collections/traits/images/output/active flags, drag/drop, copy/paste, AI personality/appearance/clothes, node vs raster edit, crop/expand/catalog | Deferred D01 |
| CharacterGenerator | Deferred: per-character sections/edit/save/catalog, source sync/detach/translate, views/images and generation | Deferred D01 |
| CharacterAnalyzer | Deferred: dedicated character structure and result editing/selection; generic image caption is insufficient | Deferred D01 |
| PoseCreator | Deferred: rig joints, mouse manipulation, AI generate, reset/load/render/download/copy OpenPose | Deferred D01 |
| VideoPromptProcessor | Deferred: structured camera/motion/style input/output and settings; generic text enhancer is insufficient | Deferred D02 |
| VideoOutput | Deferred: provider video request/settings, job lifecycle, playable original result/copy/export | Deferred D02 |
| VideoEditor | Deferred: media folders/upload/rename/drag, preview, timeline clips/audio/waveforms, seek/zoom/select/delete/resize and export contract | Deferred D02 |
| ScriptGenerator | Deferred: source schema, screenplay generation and editable structured scenes/shots/settings | Deferred D03 |
| ScriptViewer | Deferred: screenplay rendering/language/collapse and downstream shot/sequence actions | Deferred D03 |
| DataProtection/MiniGames | Deferred: source wraps games; port actual game/mini-app state and controls if re-enabled, not an invented security service | Deferred D04 |

## Deferred implementation blocks

- **D01 Character/Pose**: use native Character models and embedded image/pose controls; port source states and all actions, integration with image sequence/editor/catalog. Acceptance includes persisted multiple cards, actual consistent generation and exported OpenPose fixture. No placeholder labeled complete.
- **D02 Video**: typed Media assets, playback transport/timeline/markers, decode/seek/audio synchronization and provider job contracts; full video editor/output acceptance only after real playable exports. MediaViewer video functions belong here; its audio functionality belongs to active R05.
- **D03 Screenplay**: typed scripts/scenes/shots/translations and integration with active sequences; UI and result schema round-trip. Do not conflate prompt sequences with scripts.
- **D04 Games**: actual DataProtectionNode → MiniGames source identity; isolate game timers/lifetime/save state from graph execution. 'Game Assets' is not this feature.

These blocks are recorded so they are not forgotten, but do not run until the deferred scope is explicitly restored. New requests for an active node do not implicitly reactivate them.

## Acceptance gates and recovery reporting

For each active node, completion requires: all source ledger actions accounted for; correct creation routes; typed model/defaults; faithful inline UI; all inputs/outputs working; provider/local operation contract; terminal/error/cancel/retry semantics; save/import/undo; original asset ownership; source-driven behavior tests; manual visual evidence. Unconfigured cloud credentials may leave an explicit remote acceptance gap; do not convert that into a completed status.

Commit each coherent milestone locally. Update a checkpoint with commit, files/models/actions added, verification result, remaining failures and the precise next step. Keep passing-test statements limited to what the tests establish. Don't push or expose credentials.

Recommended next work: R01 minimal registry/layout foundations plus R02 repair, then R03 complete Gemini Chat as the first visible proof that a text placeholder has become a real node. Follow R04–R12 without silently skipping 3D/batch additions. Existing image editor remains the main product priority throughout; use its working paths as regression constraints.
