# Shimmer and Image Input crop interaction audit, 2026-10-14

## Execution plan and result

Baseline checkpoint: 902ed94. Instrument real widget interaction; measure animation separately from crop work; identify actual expensive operations; implement a coherent raster/readback/control-cache block; run consolidated contracts; repeat corner resizing and frame translation across modes; verify actual changed background pixels; verify 100-image pan/zoom regression; save evidence, commit locally and relaunch build-jump.

The user's reported 3% CPU with shimmer enabled was reproduced: 3.00% machine CPU. Final corner run: 0.88% CPU and 165.01 presented FPS, compared with 118.60 FPS before. All 661 final shimmer presentations had successful readbacks (661); the combined visible-panel backdrop SHA-256 changed across the capture. The moving background was retained, not silently disabled to improve FPS.

Image Input's expensive operation was full-card rasterization and GPU upload on every frame-control change. For 120 movements, the old 4x card generated 4,227,072,000 uploaded RGBA bytes (35,225,600 per movement), despite an unchanged source image. The projected 1x card generated 264,192,000 bytes (2,201,600 per movement): **16 times less UI upload data**. In the final traces all six crop/grid cases presented all 120 input events with no timeout/missing frame.

## Method

Release Qt 6.8.2 / native D3D11, 32 logical processors, 1594 x 994 viewport. Source: D:/Documents/Pictures/Blend_Screenshot_9.png, 1857 x 1329 pixels, selected from actual Pictures files. It is not the screenshot's 1402 x 1122 source. One ImageInput node, fitted to the viewport, 2 x 2 grid, one selected multiple-frame rectangle, batch crop and batch grid using the active source. The tests exercise interactive frame controls; they are not a benchmark of exporting a large batch of PNG files.

Shimmer and no-animation idle each capture four seconds. Crop scenarios send 120 real Qt mouse moves alternating 18 screen pixels and the initial point, through normal press/move/release handlers. The corner run uses the southeast handle; the move run uses interior handle 8; the custom-divider case uses handle >=100. Modes and initial crop bounds reset between scenarios. Worker output preview preparation on release settles before the next capture. Shader/notification/autosave diagnostic preferences are isolated; glass style and shimmer are selected only in process memory.

GetProcessTimes measures user+kernel CPU for the complete process. Machine CPU percentage = CPU ms / elapsed ms / 32 * 100. Nested GetThreadTimes GUI scopes form an **instrumented CPU profile**, not ETW stack sampling or GPU timestamp profiling. Short-function CPU attribution is approximate at the observed 15.625 ms resolution; sum of quantized calls can exceed wall duration. Wall values include child work and waiting; do not sum inclusive scopes. Scope instrumentation itself adds overhead. Worker/driver CPU is included in process CPU but not symbol-attributed per worker in these traces.

FPS is (Present count - 1) / elapsed time between first and last presentation, with existing monitor vsync unchanged. Input latency is event delivery to successful presentation. Frame ms starts after ready-image upload draining, as in the preceding zoom audit; input latency is the more complete responsiveness measure. Timer callbacks used to drive/timeout the benchmark are absent from normal launch.

## Measured interaction table

CPU columns: before corner / after corner / after translation. FPS and latency after columns: corner / translation. Divider interaction is the same divider handle in both runs.

| Mode | Before FPS | After FPS, corner / move | CPU %, before / corner / move | Input P95 ms, corner / move | Max input ms, corner / move |
|---|---:|---:|---:|---:|---:|
| single_crop | 21.43 | 165.12 / 165.07 | 3.66 / 2.00 / 2.07 | 6.11 / 6.10 | 6.48 / 6.44 |
| multiple_frames | 25.32 | 164.91 / 165.06 | 3.65 / 2.15 / 2.15 | 6.09 / 6.10 | 6.20 / 6.25 |
| multiple_grid | 22.25 | 164.66 / 164.94 | 3.70 / 2.28 / 3.03 | 6.09 / 6.10 | 7.07 / 8.11 |
| batch_crop | 22.91 | 165.69 / 164.14 | 3.57 / 2.03 / 1.93 | 6.10 / 6.12 | 6.25 / 9.39 |
| batch_grid | 21.71 | 164.65 / 164.77 | 3.56 / 2.28 / 2.89 | 6.09 / 6.10 | 6.89 / 7.12 |
| grid_divider | 18.23 | 165.40 / 164.54 | 3.30 / 2.49 / 2.42 | 6.11 / 6.10 | 6.80 / 7.31 |

## Function costs: shimmer

Counts, exclusive GUI CPU and inclusive wall milliseconds, before / after, across the four-second captures. Frame counts differ because final animation reaches monitor throughput.

| Function | Calls before / after | Exclusive CPU ms before / after | Wall ms before / after |
|---|---:|---:|---:|
| CanvasWidget::captureGlassSurfaces | 473 / 661 | 328.13 / 343.75 | 2382.77 / 131.35 |
| Qt::dispatchPaint | 26674 / 38741 | 828.13 / 156.25 | 1115.50 / 634.13 |
| Qt::dispatchUpdateRequest | 237 / 331 | 203.13 / 343.75 | 1428.90 / 857.68 |
| D3D11Device::endFrame | 473 / 661 | 0.00 / 15.63 | 57.27 / 2940.13 |
| CanvasWidget::glassOverlaysForFrame | 473 / 661 | 0.00 / 0.00 | 28.51 / 19.47 |

Before captureGlassSurfaces wall was 2382.77 ms across 473 calls (about 5.04 ms/call). Final: 131.35 ms across 661 calls. This scope includes copies, Map, QImage construction and backdrop publication, not just shader arithmetic. Qt paint-event counts are not equivalent to GPU frame counts and did not uniformly decrease; inspect their measured CPU/wall costs rather than treating event count as the optimization goal.

## Function costs: Multiple Grid corner resize

| Function | Calls before / after | Exclusive CPU ms before / after | Wall ms before / after |
|---|---:|---:|---:|
| NodeUiRenderer::renderNodeImage | 120 / 120 | 2656.25 / 296.88 | 3934.70 / 337.78 |
| TextureManager::createTextureRGBA | 120 / 120 | 562.50 / 0.00 | 509.87 / 11.06 |
| NodeUiRenderer::getNodeTexture | 120 / 120 | 78.13 / 0.00 | 4605.93 / 356.74 |
| CanvasWidget::captureGlassSurfaces | 120 / 120 | 125.00 / 31.25 | 716.69 / 32.98 |
| D3D11Device::endFrame | 120 / 120 | 15.63 / 31.25 | 16.33 / 308.48 |

## Implemented changes and correctness boundaries

1. **Projected ImageInput UI raster.** The existing runtime card-size buckets (.5/1/2/4x according to zoom and DPR) now include ImageInput. Screenspace card rasterization is sufficient for displayed UI; higher zoom selects a higher bucket. Source photo texture, normalized crop geometry, standalone CPU renders, original processing and PNG export are unchanged. No preview is substituted for the original processing source.
2. **Three staging buffers for live backgrounds.** During shimmer or crop gestures, GPU copies are submitted with Flush (non-blocking submission), and an older buffer is mapped using DO_NOT_WAIT. An outstanding read buffer is preserved until GPU completion. Three slots provide enough pipeline depth to publish at full observed animation throughput. Busy GPUs may retain the last valid background rather than blocking the GUI thread. No worker thread calls the immediate D3D context.
3. **Exact updates outside the pipeline.** Changed panel geometry, explicit capture, non-animated one-off updates and mouse release use synchronous current-frame pixels. Panel backdrops during animation/gestures can lag by about one or two frames; crop handles themselves are drawn directly on the current canvas frame. Turning animation off does not leave a pending periodic poll or repaint loop.
4. **Qt-managed control cache.** Existing graphics-effect panels explicitly use sourcePixmap for the controls layer. Qt invalidates it on real control changes. ToolPanelSurface continues to draw live children independently, preserving the earlier movement/rounded-corner contracts; it was not converted to a cached graphics effect. The added test changes button text/style and checks changed output with a stationary background.
5. **Finite event-driven scheduling retained.** No FPS limit or interval increase was introduced. GPU completion is checked only on an otherwise requested input/animation frame. Idle after release has no continuous rendering or readback polling.

The first two-buffer experiment was rejected: it rotated pending buffers too early and produced stale panel backgrounds despite high Present FPS. A repaired two-buffer variant published approximately every second frame. These intermediate measurements are excluded from the final table; the final assertion requires >80% successful background readbacks plus a changed pixel hash, in addition to FPS and input responsiveness.

## Idle, regression and verification

Corner final idle before interaction: 0 CPU ms / approximately four seconds, zero frames. Idle after release: 31.25 CPU ms / approximately four seconds (0.02% machine), zero frames. These are short samples with driver/runtime housekeeping possible, not a guarantee of exactly zero process CPU forever.

All final corner/move --assert-responsive runs exited 0. The 100-source pan/zoom regression also exited 0: pan/zoom inputs had no missing frames and idle had no presentations. Raw per-frame/input traces are retained. Visual inspection of the real GPU Multiple Grid capture confirms fitted original photo, frame handles, cell numbers, mode controls and output controls remain visible.

Consolidated final production block: tools/build-native.ps1 -BuildDirectory build-jump -Test, **33/33 suites passed in 51.41 seconds**. Includes original/pixel node contracts, glass shader tests, Qt surfaces, moved-panel/corner readback, native workspace, input, graph execution and queue tests. After a diagnostic-only translation option and formatting, the final launcher executable was rebuilt before the final profiles; no production behavior changed after the passing suite.

Reproduce from repository PowerShell:

~~~powershell
.\build-jump\PromptModifier2.exe --image-zoom-profile D:\Projects\Prompt-Modifier-v2\.build-tools\panel-recheck\report.json D:\Documents\Pictures 1 --panel-crop-profile --assert-responsive --capture-profile-frame
# Add --move-crop-profile for translation rather than corner resizing.
~~~

Raw evidence: [before](panel-crop-2026-10-14/before.json), [after corner](panel-crop-2026-10-14/after-corner.json), [after move](panel-crop-2026-10-14/after-move.json), [100-image regression](panel-crop-2026-10-14/zoom-regression-100.json), [GPU view](panel-crop-2026-10-14/multiple-grid-gpu.png).
