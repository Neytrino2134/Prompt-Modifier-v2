# MeshFlow Pipeline Manager agent operations

Use the Unreal Integration module for UE and UEFN production jobs. Its commands
call the installed AssetPackPipeline through Unreal MCP. Do not bypass Manager
by starting the plugin workflow directly when the user requests Manager control.

Run `build-jump/MeshFlowPipelineManager.exe --agent-request <absolute-request.json>`.

Agent control (smoke mode): never drive MeshFlow by clicking its buttons. Any
registered tool (`package.*`, `market.*`, `unreal.*`, `blender.*`, `media.*`, `tripo.*`) can
be called this way. When the MeshFlow window is running, the request is sent over
its local channel (`job.submit`) and runs in that window's core: no dialogs, the
call and its log show in the UI (AI Assistant tool calls, Marketplace log), and the
CLI process waits, streams the log to stderr and writes every status to
`result_path`. Without a running window the same tools run headless. Either way
each job also leaves `%LOCALAPPDATA%/MeshFlow/MeshFlowPipelineManager/AgentJobs/<jobId>.json`.
Start it with `Start-Process ... -Wait -PassThru`: the exit code is 0 for `done`.
`"tool": "meshflow.list_tools"` returns every tool with its input schema.

Agent calls of tools that need confirmation run without a dialog while Settings →
AI Agent Control is on (default). `market.submit_for_review` still needs
`"approved": true`, set only when the user explicitly asked to submit. Paths must
lie inside `granted_roots` / `authorized_pack_root` or the folders granted in the UI.

Request example:

```json
{
  "tool": "unreal.run_ue",
  "arguments": {"pack_root": "D:/Art/02_Rocks", "operation": "prepare"},
  "granted_roots": ["D:/Art/02_Rocks"],
  "approved": true,
  "result_path": "D:/Jobs/rocks-ue-result.json"
}
```

The request and result parent directories must already exist. Set `approved`
only when the user has authorized that operation for this pack. Path policy is
checked even for approved calls. Use a new result file for each operation.
Read the result JSON until `state` is `done`, `failed` or `cancelled`.
Do not interpret the launcher's process exit as completion: Windows GUI programs
can return control to the shell while the worker is still running. `ok: true`
and terminal `done` plus verified returned artifacts establish completion.
Progress is written atomically. Logs go to stderr. Do not resubmit a running job.

Sequence:
1. `unreal.readiness`, empty arguments. Verify UE 5.8 host on 8008 for Fab,
   installed plugin version, active job, UEFN connection and chosen hub.
2. `unreal.plan`, `pack_root` and `operation: prepare`. Stop on conflicts/errors.
3. `unreal.run_ue`, same arguments, approved. Uses saved Unreal Integration
   settings for FBX/GLB, LOD/Nanite, image targets, diagnostics and finalization.
   Defaults are both representations, overview + MID images, overview wireframe
   + player collision and finalization enabled. Video · Turntable 360° is on by
   default: after a passed prepare/render one MP4 per model (MID, 16:9 1K, 60 fps,
   5 s) goes to `<UE export>/Pack_*_Animations` (`data.video`); `video: false`
   skips it, `unreal.render_video` renders it again for the pack's last UE job.
4. If requested, `unreal.run_uefn`, `pack_root`, approved. This backs up and
   clears the previous pack in the configured UEFN hub before export. Verify
   the hub identity before approving this operation. An explicit `uefn_project`
   argument selects the .uefnproject for this job without changing saved UI settings.
   The optional `format` argument selects `FBX` or `GLB` for that UEFN job without
   changing the saved source format. Invalid formats are rejected before hub cleanup.
5. `unreal.list_exports`, `pack_root`. Check ZIP integrity, ProjectInfoUE and/or
   ProjectInfoUEFN, image outputs and elapsed reports. Use the returned folders.
   A renders-only partial folder is not treated as the latest complete project.

Output uses the plugin's standard `<pack>/!Unreal/FinalProject/<pack>_Unreal_DATE_TIME`
and `<pack>_UEFN_DATE_TIME` names. Do not append review-specific labels such as TRC.
Fab project archives use the engine suffix `_Project_5_8.zip`. Technical reports
and documentation stay outside the buyer project ZIP. The listing's scene count
must match the actual maps. Functional collision checks do not prove visual fit.
Never submit or publish listings unless the user explicitly requests it.

Make focused edits here and preserve unrelated changes in the enclosing PM2
checkout. Build `MeshFlowPipelineManager` and relevant tests with the shared
CMake build. A live workflow and output verification are required before
claiming that the external application integration works.

## Emergency stop

The red **Emergency Stop** button of the Tasks panel is the owner's. While it is active every
agent call that changes something is refused ("Emergency stop is active"): report that and wait,
never work around it, and do not restart MeshFlow to clear it.

## Unreal progress and warnings

Agent job files carry `progress`, `current` ("Step 2/9 · Asset renders · LOD · 15/20 images")
and `tasks` while a workflow runs (plugin 0.36.0 or newer). A `done` job whose
`data.warnings` is not empty finished with non-critical remarks: report them with the result.

## Product catalog

`products.list` / `save` / `remove` keep the public store links (MeshFlow → Statistics →
Products). Save a link only when the user gave it or it is the published page; never build one
from a portal listing id. `listing.related` returns the "More from MeshFlow" section for a
listing's description; add it when the user wants cross-links, then `listing.save`.

## FAB Publisher bridge

Every `market.*` tool that needs the bridge starts it when none answers (Settings →
Marketplace, on by default); `market.start_bridge` does only that and reports whether the
side panel is connected. Do not start `npm run bridge` yourself. The panel in Chrome connects
by itself or by the user (Agent Control); if a tool says it is not connected, tell the user
instead of repeating the whole upload. Stop a sequence at its first failed step.

The listing does not have to be open: tools that know the pack (`pack_root`) or the listing
(`listing_id`) switch to its Chrome tab or open one themselves (`market.open_listing` does only
that). Pass `pack_root` to `market.fill_listing`, `fill_formats`, `replace_format_file` and
`validate_listing` too, and do not ask the user to open the page. Ask only when the tool says the
side panel is not connected, the extension needs a reload, or Fab wants a sign-in.

## Listing preparation (Listing Editor)

Before Marketplace Publishing a pack needs its listing data (preset and
`<pack>/Marketplace/FabListing.json`). Prepare it with the `listing.*` tools;
the Listing Editor page shows the same data and reloads when an agent saves.

1. `listing.facts`, `pack_root`: numbers from the Output reports (assets, static
   meshes, LOD wording, triangles, size range, materials, maps, formats, media).
2. `listing.get`, `pack_root`: the current preset and its versions. A pack without
   one: `listing.create` with `pack_root` and optionally `from_pack` (another pack's
   preset), otherwise the template with {placeholders}.
3. Write title, description and tags from the facts only. `listing.template` gives
   the house structure and the rules (title <= 80 characters, single-word tags,
   N LODs (LOD0–LOD{N-1}), collision Auto-generated).
4. `listing.validate`, then `listing.save` with `pack_root`, `manifest` and a `kind`
   such as `agent`. Save refuses while errors remain; files.* come from Output.
5. Prices are the user's decision: keep the preset's prices or ask.

The Fab gallery is MeshFlow Motion's `<pack>/Output/MediaGallery/FAB` when it holds
`gallery.manifest.json`, else the Photoshop export `<pack>/MediaGallery/FAB`.
Read it through `Market::fabGallery()` / `Market::mediaPlan()`; `listing.facts` reports it as
`media.source` (`motion` or `photoshop`) and `media.folder`.

## Media Gallery (MeshFlow Motion)

MeshFlow Motion is the default gallery maker (needs MeshFlow Motion 1.5+ with `--agent-request`;
the executable is set in Settings → Media Gallery · MeshFlow Motion, empty = find the installed one).
Tools: `motion.status`, `motion.inspect_pack` (what is fresh, stale or missing),
`motion.gallery_render` (`pack_root`, optional `profile`, `design` v1|v2, `only`, `force`; writes
`<pack>/Output/MediaGallery/FAB`, reports progress, cancellable), `motion.video_render`,
`motion.open_pack`. The Photoshop flow (`media.*`) is the Manual tab and still copies into
`<pack>/MediaGallery/FAB`. The task queue's `media` stage runs `motion.gallery_render` when Motion
is available; otherwise it waits (finish the gallery by hand, then Retry).

Then the upload sequence: `market.create_listing`, `market.fill_info`,
`market.upload_media` (thumbnail, gallery; the gallery is followed by one GLB as the
3D preview, `kind: model` sends only that), `market.add_format` per step
(format_ue, format_blender, format_fbx, format_glb, format_gltf_file, format_uefn,
format_zbrush, then format_gltf: Fab's converted files from the GLB), `market.validate_listing`. Never submit without the
user's explicit request (`market.submit_for_review` needs `approved: true`).

## Project status and statistics

`projects.scan` reads every pack of the library into MeshFlow's database, `projects.list`
and `projects.stats` read it (unique assets: MID+LOW count once; only measured time).
`projects.set_state` writes `<pack>/meshflow.project.json`; set `published` or `rejected`
only on the user's word. Details: [docs/Statistics_and_TaskQueue.md](docs/Statistics_and_TaskQueue.md).
The Task Queue tab runs stages for several packs (`queue.*` tools). While it works,
do not start Blender, Unreal or Fab jobs of your own.

## New asset pack

`projects.new_pack_defaults` gives the catalog, the first free pack number (gaps are used) and
the categories. `projects.create_pack` (`library`, `name`, optionally `number`, `folder_name`,
`category`, `zip`) creates the folder and unpacks the source ZIP into it; then run
`blender.prepare_pack` on the returned root for `!SourceFiles` and the working blend. The
category (`<pack>/meshflow.project.json`) is changed with `projects.set_state`.

## AI 3D Generation (Tripo)

`tripo.*` tools drive Tripo Studio through the FAB Publisher Assistant panel (same bridge as
`market.*`; Tripo calls open or activate the Studio tab themselves). All take `pack_root`.

- `tripo.preset_get` / `tripo.preset_edit`: the pack preset `<pack>/<folder>-tripo-preset.json`
  (assets, views front/back/left/right, switched-off views, jobs). Edit selection, swap or assign
  views, `import_file`, `enabled`, `model_id` of a job checked in Studio, `rescan`.
- `tripo.studio_state` (panel and queue; imports finished downloads), `tripo.queue_load` (no folder
  picker needed in Chrome).
- `tripo.queue_generate` **spends paid credits**: only on the user's request, with `approved: true`
  and `max_credits` per asset; choose `assets` or `count` (e.g. 2 = the next two selected ready
  assets). It waits, exports and moves each model to `<asset folder>/<asset without _2x2>.glb`.
- `tripo.queue_download` (`download`, `redownload`, `check`), `tripo.import_downloads`,
  `tripo.queue_stop`. `tripo.forget_jobs` (approved) only after the user asks and Studio was checked.
- Single generation: `tripo.single_upload`, `tripo.single_generate` (approved, credits),
  `tripo.download_model`.

Too few credits is not an error: the result is `ok` with `credits_short: true`, `not_generated` and a
warning; tell the user and do not retry until they have added credits.

Never repeat a generation after an error without checking the asset's job: `submitting` means Create
may have been pressed. Chrome's downloads access must have been allowed once with a download button
in the panel. An "older than MeshFlow" error means: reload the extension in chrome://extensions
(the user does it) and restart the bridge. Details: `docs/AI_3D_Generation.md`.

## Blender packs: status, start options and cleanup

A pack is finished when Blender's Phase 2 is complete (`blender_phases.finished` in
`projects.list`); do not start it again. `blender.pipeline_start` options left out use the
start dialog's defaults: Unreal Export + ZBrush, skip rebake, Resize Before LODs to 3 m,
FBX + GLB. State them when the user asked for something else.

`cleanup.preview` (`source_dir`, `mode`: TEMP, PHASE2 or ALL) only lists files; no Blender is
started. `cleanup.pack` deletes them for good: run it only on the user's explicit request for
that pack and mode, with `approved: true` and `expect` from the preview. `service.scan_temp`
finds `.blendN` / `.blendAutosaveN` files in any granted folder; `service.delete_temp` removes
returned entries (Recycle Bin by default) under the same approval rule.

`service.delete_pack` removes a whole pack folder (backed up by default) and drops it from
the statistics; `service.delete_backup` removes a backup for good. Both need
`approved: true` and the user's explicit request naming the pack. Keep the backup unless the
user asked to delete without one. `service.list_backups` / `restore_pack` bring a pack back.

## "Запусти пак N" — starting a pack by its number

1. Find the pack of the catalog whose folder starts with that number (`projects.scan`). With
   several candidates (a pack and its `_TEST` copy) ask which one. A finished pack or one with
   working files is not cleaned or restarted unless the user asked for it.
2. Ask both questions in one message, in the user's language:
   - «Пожалуйста, выберите профиль LOD»: Simple / Standard / Detailed / Complex / Custom;
   - «Выберите высоту в метрах» (or «без resize»). The method is always First Asset Multiplier.
3. In the same turn start a **2 minute timer** (a background command that sleeps 120 s, or the
   scheduler of your environment) and wait for whichever comes first.
4. An answer in time: use it; a part left out takes its default. No answer when the timer
   ends: start anyway with **Standard LODs and no resize**, and say that the defaults were used.
5. Start through the Task Queue: `queue.add` with the pack, stages `prepare` and `blender` and
   `blender_options` — `{"lod_preset":"standard","resize":false}`, or with a height
   `{"lod_preset":"…","resize":true,"resize_height":3,"resize_mode":"FIRST_FACTOR"}` — then
   `queue.start` (approved). Other options follow Blender Processing; Version Index is 01 and
   the asset name is the folder name without its number. Follow `queue.status` to the end and
   report the MeshFlow check.

## Task Queue

With the window running, `queue.add` (`pack_roots`, `stages`), `queue.start` and
`queue.status` drive the Task Queue; `queue.pause`, `stop`, `retry`, `remove` steer it.
UEFN and Fab draft steps need `accept_effects`, only on the user's word. A Blender step is
done only when MeshFlow's report (`<pack>/batch_reports/meshflow/*.json`) is `verified`.

## Telegram remote

The bot lives in `modules/Remote`. Control of the task queue from the chat is the owner's
setting: never enable it yourself. Never read, print or pass the bot token;
do not start the bot, send messages or widen what notifications contain without the owner's
request. Control commands follow the stages and rules of [docs/Remote_Plan.md](docs/Remote_Plan.md).
The old standalone MeshFlow Remote must not run beside it.

## Full asset pack by number

"Сделай ассет пак N" authorizes a full local delivery. Resolve N to the unique
source pack, then run the UE 5.8 and UEFN branches of the sequence above with the
production settings. Use a verified successful branch from the same source
revision when recovering a partial job. Confirm the exact hub identity through
readiness. The configured hubs are temporary and prior imports may be cleared
through the scoped tools without a separate user confirmation. Keep finished
deliveries and source assets outside the cleanup scope.

Recover from correctable hub state and rerun the failed branch. After a timeout,
check the persisted job state before retrying. Treat missing required artifacts
as incomplete even if the worker exits successfully. Verify both project ZIPs,
ProjectInfo JSON, documentation ZIPs and requested media before reporting success.

After a plugin deployment, confirm that the editor serving MCP was restarted
with the new files. Resolve duplicate instances of the same temporary hub
before retrying a failed workflow.

## Mesh Check (between Blender Processing and Unreal Integration)

`meshcheck.check` (read-only) scores every `_MID` mesh of the worker's open blend: 0 is clean; 5 or more is flawed (dense
spirals, long-edge fans, crossing or folded faces). Use it first and show the user the table.
`meshcheck.repair` (needs approved:true; changes the live scene, writes backups and re-exports) rebuilds the flawed meshes:
backup to `<pack>/MeshCheck/<run>/before`, Smart Seams, Final Mesh Retopo (old mesh kept as `<name>_BCKP` in the excluded
`MeshCheck_Backup` collection), unwrap + pack, automatic revert when the score does not improve, ReBake with LODs and re-export.
It returns at once; poll `meshcheck.status` every few seconds until `state` is `completed` or `failed` and report each
mesh's `outcome` (repaired / reverted / clean / failed) with before and after scores. Do not start a second run while one is
running, and do not touch the scene meanwhile. Options: `objects`, `angle` (30), `target` (0 = keep face count),
`min_score` (5), `force`, `rebake`, `rerender`, `cleanup`, `smooth`, `uv_attempts` (3), `uv_fix_only`, `reexport_only`. The same flow is Phase 3 in Blender (Batch Import); its operators sit in Mesh Finalization > Mesh Check. The worker needs the add-on's `scripts/agent/scripts/manifest.json` (the default).
Details: AI Retopo Toolkit `docs/MESH_CHECK_PLAN.md`. Unreal import should wait for a finished repair.
Since add-on 0.4.35.113 a repair or a partial Reexport keeps every other asset in the pack MeshInfo and in
MeshInfo_FBX/GLB/GLTF.json (missing files are taken from the per-format reports when they are still on disk).

## Reexport (Blender Phase 4)

`blender.assets_reexport` (needs approved:true) exports the prepared assets of a finished pack again and rebuilds
`MeshInfo.json` plus `MeshInfo_FBX/GLB/GLTF.json` from the scene. Pass `blend` = the pack's working `.blend` (Blender opens it)
and `asset` = `"all"`, an asset number from `blender.assets_list`, or an exact collection. `options` (omitted keys keep the
scene's Reexport settings): `formats` (`FBX`, `GLB`, `GLTF`, `BLEND`), `modules` (`[]` = export only; `rebake`, `rename`,
`resize`, `relod`, `emission`, `orm`, `rerender`), `json` (true), `clear_output`, `glb_mode`, `gltf_mode`,
`glb_embed_textures`, `gltf_embed_textures`, `height` + `resize_mode` (for `resize`), `render_passes`. It returns a job id;
poll `blender.job_status` until `completed` or `failed`. Before an Unreal / UEFN run, check that every MeshInfo lists all assets
of the pack; if one lists fewer, run a Reexport with `formats` `["FBX","GLB","GLTF"]` and `modules` `[]` first.
The same action is the Reexport panel on the Blender Processing page. `blender.assets_rename` with unchanged names does not fix
a short MeshInfo.
