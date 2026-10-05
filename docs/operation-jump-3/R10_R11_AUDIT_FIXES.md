# R10/R11 audit repair report

Date: 2026-10-05. Repository: D:\Projects\Prompt-Modifier-v2.
Implementation commits: b46be0b, 88dc4d4. Original audited commits: 906b7ef, ae81ed6.

## Findings and corrected behavior

| Finding | Correction |
|---|---|
| Cancel modified an iterated active-task hash and dispatched more work | Invalidate execution epoch first, detach task handles, stop admission, cancel detached handles, publish one terminal state. Ignore stale callbacks. |
| Queued inputs or saved slices changed underneath requests/packs | Freeze original bytes at batch admission; use per-slice-operation UUID directories; transforms create new files. |
| BatchPrepare graph execution/ports were absent | Local graph projection handles upstream collections, named front/back/left/right, primary and complete image collections, typed multiview, selected model and ZIP reference. ThreeDViewer relays model/snapshot. |
| React collection alias became front image | Add out_image/out_images and map React image/all_images distinctly. Preserve named view outputs independently. |
| React data URLs were mistaken for file paths | Reuse validated image materialization for inputImages, slicedImages, activeViews and pack views/previews. |
| Task IDs, overall progress, resume and selective retry were missing | Publish typed execution state; atomically journal state/endpoint; persist remote IDs at submission; resume via status GET; skip successful packs; failed-only UI selection. Unknown submission blocks automatic POST. |
| Node/canvas callbacks lacked lifetime/origin checks | QPointer, scene lifetime and exact node identity guard UI projection. Stop queued admission if the origin disappears; release canvas batch ownership on completion. |
| Active-pack edits left old generation results attached | Synchronize selected pack views/mutes; clear stale task/result fields on changed inputs. Pack duplication/deletion restores the correct active views; settings use undo commands. |
| Large collections and important UI actions were unreachable | Scroll input/slice/pack lists; context/in-node menus expose assign/load/clear, rotations/flips/swaps, grid/gutter/dividers/bounds, duplicate/delete/range/failed selection, single-pack export, diagnostics/recovery. Slice All creates packs as React does. |
| ZIP silently succeeded with missing views or partial entries | Respect muted views, React Pack_N_name layout, valid full-resolution PNG slots, checked ZIP writes and size bounds; QSaveFile preserves previous output after failure. |
| History double-click and recipe restore differed from the report | Double-click opens original gallery; separate restore-settings action reconstructs AI Image Editor recipe including provider/workflow/bindings/model/format/transforms and original references. It never starts generation automatically. |
| Cache cleanup was unused, exceeded quota and identified ownership only by location | Run startup cleanup, track generated thumbnail ownership, enforce file-plus-total quota, skip foreign/symlink files, use atomic thumbnail/index writes and serialized cache mutations. |
| Clipboard test claimed coverage it did not have | Test three populated node types and a Model3D edge, fresh IDs, pack views/results and generator settings; pasted nodes receive a separate checkpoint identity. |

## Verification

Command: `powershell -ExecutionPolicy Bypass -File tools/build-native.ps1 -BuildDirectory build-jump2 -Test`.
Result: Release build succeeded; all 8 suites passed in 7.30 seconds. `git diff --check` clean.
Build: `D:\Projects\Prompt-Modifier-v2\build-jump2\PromptModifier2.exe`.

The batch fixture uses a local HTTP server and isolated TripoClient. It checks two active slots, cancellation without queued dispatch, immutable original upload pixels after source mutation, durable remote IDs, resume without duplicate submission, one failed pack retried without regenerating completed packs, ZIP entry names/mutes and failed-export preservation.
Image/document tests additionally cover nonuniform dividers, unchanged old slices, foreign-cache safety and exact quota, graph image collection/model routing, embedded React image materialization, recipe restore, undo, and populated clipboard round-trip.
No new real paid Tripo generation or full manual visual acceptance was performed. Passing tests establishes these contracts, not complete React parity.

## Recovery and operator behavior

- Run/Resume skips success packs. Interrupted packs with known remote IDs are monitored again without POST. Failed terminal packs may be explicitly retried.
- Unknown submission without an ID remains blocked; the node menu offers reset only after the operator has verified the remote task is absent.
- The node's batch_checkpoint_id points to an atomic journal in AppLocalDataLocation/batch3d-jobs. Recover durable checkpoint reloads packs/results and checks the original server endpoint.
- Original and transformed/sliced assets are outside the thumbnail cache. Cleanup targets only ownership-indexed thumbnail files. Legacy unindexed cache files are conservatively retained.
- Graph evaluation prepares/projects BatchPrepare data; paid batch execution remains the explicit Run/Resume button, so connecting a preview cannot silently launch generation.

## Remaining global migration work

R10 still needs complete React visual/action-ledger acceptance and real Tripo execution acceptance. Secondary controls currently use native menus/dialogs. R11 still needs complete common queue/rebuild/recovery UI, unknown-field/document and full undo acceptance. R02 Comfy recovery and R12 DPI/performance/source-native visual evidence remain. Character/Pose, video, scripts and games remain deferred. These global blocks are not marked complete by this repair.

## Implementation file manifest

- `src/app/HistoryModal.cpp`
- `src/app/HistoryModal.h`
- `src/app/MainWindow.cpp`
- `src/canvas/CanvasWidget.cpp`
- `src/canvas/CanvasWidget.h`
- `src/canvas/NodeFactory.cpp`
- `src/commands/BatchPrepareSettingsCommand.h`
- `src/core/batch/BatchPrepareNodeState.cpp`
- `src/rendering/NodeUiRenderer.cpp`
- `src/serialization/SceneSerializer.cpp`
- `src/services/Batch3DExecutionService.cpp`
- `src/services/Batch3DExecutionService.h`
- `src/services/GraphExecutionEngine.cpp`
- `src/services/ImageLoader.cpp`
- `src/services/ImageRecipeRestore.h`
- `src/services/ThumbnailCache.cpp`
- `src/services/ThumbnailCache.h`
- `src/services/TripoClient.cpp`
- `src/services/TripoClient.h`
- `tests/BatchProtocolTests.cpp`
- `tests/ImageContractTests.cpp`
