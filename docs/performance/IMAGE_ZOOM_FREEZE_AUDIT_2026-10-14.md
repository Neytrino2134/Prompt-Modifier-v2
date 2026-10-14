# Prompt Modifier 2: image zoom freeze audit, 2026-10-14

## Result and execution plan

Baseline checkpoint: 0f7e85f. Reproduce with real input files and shimmer disabled; instrument the existing import, camera, culling, raster, decode and upload paths; rank measured costs; implement one coherent scheduling/cache block; run the complete native build and tests; repeat 10/50/100/133/200 scenarios; save raw evidence; commit locally and relaunch the actual build-jump executable. No architecture replacement, FPS cap, permanent render loop or original-media conversion.

Two different failures were confirmed. Camera panning changed camera state without requesting a frame: with shimmer off, 24/24 pan inputs produced zero frames. Shimmer supplied incidental redraws and hid this regression. Separately, first overview and return to overview synchronously decoded originals on the GUI thread and re-created large GPU resources. Before: first frame 2468.45 ms and zoom-out frame up to 436.18 ms. After: all requested pan/zoom inputs presented a frame and no GUI original decode occurred in the measured ImageViewer path.

## Measurement method and limits

Release build, native Qt 6.8.2 / D3D11, 32 logical processors, viewport 1594 x 994, existing vsync unchanged. Qt events are sent through the real widget input handlers; successful D3D Present calls are counted. Three-second startup warmup, import/overview completion, pan, zoom in, zoom out, then three seconds without input/animation/jobs. Diagnostic code uses 50/10 ms finite polling only to detect scenario completion; those polls are absent from normal application execution.

Source: D:/Documents/Pictures. Current inventory has 156 Qt-readable files; this differs from the earlier screenshot of 133 files. Cases through 133 select sorted distinct files. The 200 case copies those 156 plus 44 byte-identical copies to **200 distinct physical paths** in an ignored fixture directory, forcing separate file/cache identities; it is not 200 unique image contents. Raw reports contain the complete file/dimension/size manifest. Originals are untouched.

Baseline uses 24 commands per interaction; final runs use 120 to measure sustained presentation, with alternating 8-pixel pan and wheel steps of +/-120. Zoom eventually reaches the existing zoom bounds; subsequent wheel commands at the bounds remain part of the sustained-input trace. Reported FPS is (present count - 1) / time between first and last presentation, not reciprocal CPU render time and not phase duration including the 500 ms settling pause. Release after pan can produce one extra valid presentation.

CPU profile is **instrumented**, using GetProcessTimes and nested GUI GetThreadTimes scopes, not an ETW/PIX sampled stack trace. CPU counters showed 15.625 ms granularity: short-function attribution is approximate and summed per-call CPU can exceed the corresponding wall sum due to boundary quantization; inclusive scopes cannot be summed with children. Worker decode/convert/copy counters are wall durations delivered with completed jobs, not per-worker CPU stack attribution. DXGI QueryVideoMemoryInfo measures process video-memory usage/budget; tracked texture bytes include mipmaps. GPU execution duration/driver-internal copies were not separately sampled.

Frame ms covers render through Present, starting after the ready-image upload preamble. Input-to-present latency includes that preamble and is the better complete responsiveness measurement. Memory is sampled per presented frame and phase endpoint, so transient allocations between samples may be missed. Import duration includes a 500 ms quiet completion window. Final idle samples are three seconds, not a long-term promise of exactly zero CPU; the earlier dedicated 60-second empty/two-node audit remains separate.

Recovery field is the first probe observing no pending decoder, upload, deferred chrome or render timer after the final presented input. A value <0.01 ms means queues were already drained at that probe, not that end-to-end zoom latency was zero. A 10 ms diagnostic probe interval applies when recovery actually waits.

The first final 50-image run showed an unexpected visible-count change during +/-8 px pan and a 49.50 ms input outlier. Its cause was not established; external desktop input is possible because these are real foreground windows. It is retained as after-50-first-run.json. The repeated run had constant 50 visible nodes during pan and is used in the main table. Do not hide the original outlier or interpret a single controlled repeat as a worst-case OS scheduling guarantee.

## Five largest measured initial GUI costs

CPU is exclusive; wall is inclusive (thus includes nested decoding for card rasterization). Numbers are total milliseconds for the import/overview capture, before / after on the same first 100 sources. Fifth place ties several scopes at the observed CPU quantum; glass readback is listed explicitly rather than claiming a unique fifth rank.

| Function | Calls before / after | Exclusive CPU ms before / after | Inclusive wall ms before / after |
|---|---:|---:|---:|
| PreviewImageCache::getOriginal | 200 / 0 | 1640.63 / 0.00 | 1716.48 / 0.00 |
| NodeUiRenderer::renderNodeImage | 100 / 100 | 593.75 / 78.13 | 2316.69 / 51.64 |
| TextureManager::createTextureRGBA | 300 / 200 | 265.63 / 0.00 | 408.80 / 23.90 |
| MainWindow::updateStatusInfo | 102 / 2 | 46.88 / 15.63 | 54.67 / 2.41 |
| CanvasWidget::captureGlassSurfaces | 3 / 68 | 15.63 / 46.88 | 94.51 / 172.66 |

The old raster path made 200 getOriginal calls: 100 actual GUI decodes plus cache-hit lookups from the image-layer sink. During zoom-out, 50 original evictions were followed by 50 GUI re-decodes, 50 card rasters and 100 uploads; getOriginal alone used 1046.88 ms exclusive CPU / 1074.13 ms wall across that phase. Missing original GPU residency incorrectly invalidated otherwise unchanged cached UI cards.

## Findings across the requested pipeline

1. **Viewport culling works.** Before, zoom-in submitted an aggregate 560 visible / 1840 culled entities across 24 frames. After, the 100/133/200 traces range from the complete overview down to 4 visible nodes. Offscreen nodes are excluded from draw submission; there is no zoom-triggered mutation of all source nodes.
2. **LOD was missing for ImageViewer.** Every scale used original image textures plus UI cards supersampled at 4x. Now the display requests power-of-two 128/256/512/1024/2048 image previews according to projected size and DPR, and .5/1/2/4x UI raster buckets. Original processing, upload/export and standalone CPU renders retain their original-resolution path. The 2048 display cap should be revisited if pixel-inspection requirements extend beyond this canvas preview.
3. **Three GPU copies per source path existed.** Import eagerly uploaded a path-keyed image that ImageViewer never consumed, in addition to its file-keyed original photo texture and card texture. Before overview: 300 textures, 2924.42 MiB tracked and 3177.28 MiB DXGI local usage. DXGI budget was 23370 MiB: this was not evidence of VRAM exhaustion. After 100 overview: 200 useful card/preview uploads and 16.46 MiB tracked textures. Different LODs can coexist within an eviction budget, rather than uploading every frame.
4. **UI-thread decode was the dominant CPU blocker.** ImageViewer now schedules scaled QImageReader decode, conversion and pixel-copy work through the existing loader worker pool (up to four concurrent jobs). Some image plugins still allocate/decode full temporary buffers even for scaled requests; bounded worker concurrency limits that multiplication. No full original getOriginal calls occur on the GUI thread in any final measured phase.
5. **Qt card work was excessive, not every Qt paint expensive.** Original decode was nested inside QPainter card generation. Card geometry/chrome is now independent of photo texture residency; view-scale buckets control raster size. A 4 ms per-frame raster-work budget defers unfinished cards into finite additional frames. It is a work-scheduling budget, not an FPS cap; one raster can overrun it. Ready GPU uploads are limited to four per render callback so a large batch does not monopolize the event loop.
6. **Zoom requests new display LOD only when needed.** Cached same-bucket cards are reused. Changing a raster bucket can rebuild visible chrome; changes do not rewrite scene/media data. Worker completion requests the necessary next frame. Lower/higher resident LOD stays visible while a replacement decodes.
7. **Event-driven rendering is preserved.** Pan, gesture, press/release, frame-all, zoom actions and zoom slider now explicitly invalidate the canvas. Deferred raster/upload work schedules only until drained; no permanent rendering timer or animation dependency was introduced. Failed image preview keys are remembered so corrupt inputs cannot create endless decode/repaint retries.
8. **Repeated HUD layout was measurable.** Before: 102 synchronous status refreshes for a 100-node import. Dirty-scene status updates now coalesce with a zero-delay single-shot callback. Required status and canvas updates remain active.
9. **Caches are bounded soft budgets.** Original/preview GPU textures retain the existing 512 MiB budget; node cards add a 128 MiB budget. Current/previous-frame visible resources are pinned, so these are not hard caps. CPU originals remain authoritative for editing/export; this change targets bulk-imported ImageViewer nodes, not a wholesale conversion of ImageInput/AI editor rendering.
10. **No idle render regression.** All five final cases have zero Present calls, zero pending decodes and no ready uploads during the idle capture. Four cases measured 0 CPU ms; the 133 case measured one 15.625 ms process CPU quantum over approximately three seconds (about 0.016% of the 32-thread machine). This is near zero, not a claim that driver/runtime housekeeping never runs.

## Priorities and remaining boundary

Implemented P0: explicit camera/input invalidation with shimmer off. Implemented P1: remove unused import texture copy and move ImageViewer display decoding to the existing worker loader with projected LOD. Implemented P2: separate photo/chrome cache residency, schedule finite bounded raster/upload work, bound GPU caches and coalesce bulk status layout. Original source processing and background features remain active.

Glass readback remains measurable (about 2.54 ms wall per frame during the 100-image import); its total rises because asynchronous import now presents many incremental frames. It is not the confirmed multi-second blocker and was not disabled. Any further change should measure/validate the actual glass composition dependency first. This fix covers the reported separate-image import/overview workflow; it does not establish performance for 200 simultaneous AI editor/crop nodes or arbitrary corrupt/huge files.

## Final interaction measurements

Input P95 columns are pan / zoom in / zoom out. Input maximum is across those three phases. Recovery columns are zoom in / zoom out after last presented input. These are observed measurements on this machine, not guaranteed latency bounds.

| Images | Pan FPS | Zoom in / out FPS | Input P95 ms, pan / in / out | Max input ms | Max zoom frame ms | Recovery ms, in / out |
|---|---:|---:|---:|---:|---:|---:|
| 10 | 165.17 | 160.82 / 155.72 | 7.72 / 8.19 / 8.30 | 13.95 | 13.81 | <0.01 / <0.01 |
| 50 | 164.75 | 153.02 / 155.46 | 6.61 / 8.27 / 7.74 | 15.27 | 13.07 | <0.01 / <0.01 |
| 100 | 165.08 | 151.26 / 148.54 | 7.53 / 8.32 / 8.95 | 20.96 | 20.44 | <0.01 / <0.01 |
| 133 | 161.26 | 151.55 / 155.26 | 7.99 / 8.48 / 8.20 | 14.47 | 13.69 | <0.01 / <0.01 |
| 200 | 162.83 | 151.21 / 152.59 | 8.56 / 8.38 / 8.40 | 14.63 | 13.54 | <0.01 / <0.01 |

| Images | Overview tracked GPU MiB | Overview private / working RAM MiB | Max phase-end tracked GPU MiB | Idle process CPU ms / ~3 s | Idle frames |
|---|---:|---:|---:|---:|---:|
| 10 | 9.45 | 346.07 / 301.06 | 61.57 | 0.00 | 0 |
| 50 | 8.06 | 269.23 / 267.73 | 93.53 | 0.00 | 0 |
| 100 | 16.46 | 345.54 / 299.26 | 84.23 | 0.00 | 0 |
| 133 | 21.78 | 352.82 / 301.73 | 102.87 | 15.63 | 0 |
| 200 | 32.53 | 366.78 / 305.32 | 115.25 | 0.00 | 0 |

For 100 sources, initial maximum frame fell from 2468.45 to 7.28 ms; zoom-out maximum from 436.18 to 20.44 ms. Overview private memory fell from 4138.99 to 345.54 MiB and tracked GPU memory from 2924.42 to 16.46 MiB. Baseline pan had zero frames for 24 inputs; final pan presented all 120 inputs (plus release). The extra total worker work during LOD changes is asynchronous and must not be confused with UI blocking.

## Validation, reproduction and preference correction

Final build: tools/build-native.ps1 -BuildDirectory build-jump -Test, **33/33 CTest suites passed**, 50.83 seconds. Includes node pixel/original-resolution contracts, input, notifications, graph/queue behavior and native workspace smoke. All five final --assert-responsive runs exited 0. No tests were skipped, golden images replaced or original pictures edited. A notification test now asserts its card exists before dereferencing it.

Run from the repository in PowerShell (use an empty output directory; diagnostic session/settings are isolated):

~~~powershell
.\build-jump\PromptModifier2.exe --image-zoom-profile D:\Projects\Prompt-Modifier-v2\.build-tools\zoom-recheck\report.json D:\Documents\Pictures 100 --long-interaction --assert-responsive
~~~

This audit found an error in the previous diagnostic settings isolation: the explicit organization/application QSettings constructor did not honor the intended default INI format. That older diagnostic mode had written the 60-minute autosave interval into normal settings; an early image-profile run also muted normal notifications. Diagnostic constructors and notification preference readers now explicitly select defaultFormat/UserScope, and diagnostic autosave override stays in memory. Notifications were restored; autosave was restored to **5 minutes as explicitly chosen by the user**. The previous idle report's claim that settings had been preserved is corrected by this note. Production shimmer preference is preserved; each benchmark turns shimmer off only in memory.

Raw before/after traces and the anomalous first 50 run: [image-zoom-2026-10-14](image-zoom-2026-10-14/summary.json). See each JSON for function CPU/wall profiles, per-frame visible/culled counts, memory, presentation times, worker timings and pending queues. Only the 100-source baseline was measured before fixes; no fabricated before figures are supplied for other counts.
