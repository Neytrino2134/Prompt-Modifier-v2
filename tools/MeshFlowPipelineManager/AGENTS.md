# MeshFlow Pipeline Manager agent operations

Use the Unreal Integration module for UE and UEFN production jobs. Its commands
call the installed AssetPackPipeline through Unreal MCP. Do not bypass Manager
by starting the plugin workflow directly when the user requests Manager control.

Run `build-jump/MeshFlowPipelineManager.exe --agent-request <absolute-request.json>`.
This starts a windowless Manager worker using the same registered tools as the UI.
The resident GUI stays open. This is a CLI transport, not an MCP server and not
the resident GUI's unfinished `job.submit` IPC handler.

Request example:

```json
{
  "tool": "unreal.run_ue",
  "arguments": {"pack_root": "D:/Art/02_Rocks", "operation": "prepare"},
  "authorized_pack_root": "D:/Art/02_Rocks",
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
   + player collision and finalization enabled. Video is not included.
4. If requested, `unreal.run_uefn`, `pack_root`, approved. This backs up and
   clears the previous pack in the configured UEFN hub before export. Verify
   the hub identity before approving this operation. An explicit `uefn_project`
   argument selects the .uefnproject for this job without changing saved UI settings.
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
