# AI 3D Generation: Tripo Studio through Publisher Assistant

## Who does what

| Part | Role |
| --- | --- |
| MeshFlow Manager | Owns the pack: preset, view layout, selection, results in `!SourceFiles`, UI and `tripo.*` agent tools |
| Publisher Assistant bridge (Node) | Reads the pack's images from disk and streams them to the panel; no folder picker is needed |
| Publisher Assistant panel | Holds the Tripo queue, uploads to Studio, creates, waits, exports |
| Tripo Studio tab | Does the generation (paid credits) |

Chrome does not let an extension read a folder by itself after a restart: the preset restores the
layout but the images need a new folder pick. Through the bridge the Manager supplies the files, so
the pick is not needed.

## Preset

`<pack>/<pack folder>-tripo-preset.json`, the extension's own format (version 1):
`folderKey`, `folder`, `pathHint`, `autoExport`, `assets[]` with `folder` (relative to the pack),
`selected`, `files` (view → file name in the asset folder), `disabled` views (not uploaded) and
`job` (`submitting`, or `submitted|generated|exported` with `modelId` and the exported `file`).
The Manager reads, edits and writes it; the panel's jobs are merged back after every pass.

## Flow of a queue pass

1. `tripo.queue_load`: the bridge reads the preset and images, the panel shows the same queue.
2. `tripo.queue_run`: generate (and export), for the chosen assets, with a credit limit per asset.
3. The Manager follows `queue_state`, stores the jobs in the preset and moves exported files into
   the asset folder as `<asset>.<ext>` (`Meteorite_Rocks_001.glb`).

A download sorter (Prompt Modifier 2) may move the export to `Downloads/GLB` before MeshFlow
sees it: MeshFlow looks in the download folder's subfolders and the sorter's destination too.
Chrome's downloads access must be allowed once in the panel; exports made with Studio's own button
or the panel's single **Download model** keep Studio's file names and are not imported.

## Safety

- Generation spends credits: `tripo.queue_run` with `generate` needs `approved: true`, set only on
  the user's request, and `max_credits` per asset. An asset with a recorded job is never created again.
- A job stuck in `submitting` is checked in Studio by a person before it is reset.

## Stages

1. Extension: bridge tools for the queue, exported file path, download permission, Studio tab.
2. Manager core: preset module and `tripo.*` tools.
3. Manager UI: AI 3D Generation page (queue and single generation, view tiles, previews).
4. Live test on pack 25: pairs of assets, then the rest.
