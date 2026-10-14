# Prompt Modifier 2: measured idle CPU audit, 2026-10-14

## Execution contract

Baseline checkpoint: 58cbd74 (local). Profile the existing renderer before changing scheduling; isolate the workspace and settings; complete the render/async/timer block; build and run consolidated contracts; repeat the same native D3D11 scenarios; verify invalidation, return to idle and interactive throughput; commit locally and relaunch build-jump. All steps completed.

## Settings isolation correction

The subsequent [image zoom audit](IMAGE_ZOOM_FREEZE_AUDIT_2026-10-14.md) found that the original diagnostic QSettings constructor wrote the 60-minute autosave interval into normal settings despite the intended INI isolation. This contradicts the preservation claim below. Explicit settings-format constructors now fix isolation; autosave was restored to the user-selected 5 minutes. The original CPU measurements remain evidence of their stated rendering conditions.

## Method and conditions

Release build, Qt 6.8.2, native D3D11, 32 logical processors, physical viewport 1594 x 994. Each scenario has a 15-second warmup followed by a 60-second capture. The second scene contains two stationary nodes, no selected text editor, image decode or generation work. No input events were observed. Startup notifications finish during warmup.

The profiler measures process CPU using GetProcessTimes, individual threads using GetThreadTimes with handles retained across the capture, and nested GUI function scopes using GetThreadTimes plus QElapsedTimer. Frames count successful Present calls rather than timer invocations. Qt notify records timer receivers, paint/layout/update events; QAbstractEventDispatcher records awake/aboutToBlock signals. The latter are dispatcher signals, not an undocumented count of every internal Qt loop iteration.

CPU is accumulated user + kernel execution time. Machine percentage = CPU milliseconds / elapsed milliseconds / 32 * 100; one-core percentage omits /32 and can exceed 100. Wall time includes waits and must not be read as CPU consumption. Function timings use scheduler-quantized CPU counters (15.625 ms quanta observed); short-function attribution is approximate. Missing rows with zero calls mean the function was not executed. Inclusive costs must not be added to their child scopes. Scope instrumentation is enabled only during explicit capture; normal launch takes the inactive branch.

Use an isolated INI settings directory and explicit profile session path, with Qt test-mode data paths. Glass shimmer is off to satisfy the requested **no animations** condition. Autosave remains installed; its isolated test interval is 60 minutes so a success-toast animation does not contaminate the capture. Production autosave, clipboard retention, network operations and animation preferences are preserved. The initial five-second warmup run was discarded because notification animations were still ending.

Two after-fix runs both stayed below 0.005% machine CPU. The saved final run freezes thread endpoints before report/JSON construction. Driver housekeeping shifts between the two intervals; this residual is not a recurring application render loop. Before-fix thread snapshots have a small sequential sampling/diagnostic boundary cost; they were not symbol-stack sampled. The dominant unnamed baseline thread remains explicitly unidentified, rather than being assigned a guessed function or DLL.

Raw evidence: [before](idle-cpu-before-2026-10-14.json), [after](idle-cpu-after-2026-10-14.json). All threads, including zero-CPU threads, are retained in JSON.

## Process and rendering

| Scene | Before CPU ms | After CPU ms | Before machine CPU | After machine CPU | Before presented FPS | After presented FPS | Before render calls/s | After render calls/s |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Empty canvas | 61968.750 | 15.625 | 3.228% | 0.000814% | 165.017 | 0.000 | 165.017 | 0.000 |
| Text Input + Image Input | 62843.750 | 78.125 | 3.274% | 0.004069% | 165.044 | 0.000 | 165.044 | 0.000 |

| Counter / 60 seconds | Empty before | Empty after | Two nodes before | Two nodes after |
|---|---:|---:|---:|---:|
| presented_frames | 9901 | 0 | 9901 | 0 |
| qt_paint_events | 739785 | 0 | 743510 | 0 |
| qt_update_requests | 4965 | 0 | 4990 | 0 |
| layout_requests | 78 | 0 | 51 | 0 |
| polish_requests | 0 | 0 | 0 | 0 |
| event_dispatcher_awake | 9930 | 28 | 9980 | 22 |
| event_dispatcher_about_to_block | 0 | 14 | 0 | 11 |
| input_events | 0 | 0 | 0 | 0 |

The old precise 1-ms repeating timer actually ran at approximately 165 calls/s because frame work and presentation consumed time. Hidden windows still polled at 100 ms. Every static frame captured visible glass rectangles back from GPU memory and invalidated Qt backing stores. After the fix there were **zero render, glass capture, node-cache validation and Qt paint calls** in both idle captures. Geometry/style/layout were not recomputed in the final idle capture. NodeLayout::getTextFields was not called during either baseline idle interval: node cards were already cached, so rewriting that layout path would not address this measured bottleneck.

## Function CPU attribution

CPU columns below are exclusive milliseconds per capture. Source function and Qt dispatch scopes are separated from timer wrappers. Calls and inclusive/wall costs remain available in JSON.

| Function | Empty before CPU ms | Two nodes before CPU ms | Empty after CPU ms | Two nodes after CPU ms | Two nodes before calls | Two nodes after calls |
|---|---:|---:|---:|---:|---:|---:|
| CanvasWidget::captureGlassSurfaces | 2703.125 | 3218.750 | 0.000 | 0.000 | 9901 | 0 |
| CanvasWidget::glassOverlaysForFrame | 31.250 | 31.250 | 0.000 | 0.000 | 9901 | 0 |
| CanvasWidget::onRenderTick | 0.000 | 15.625 | 0.000 | 0.000 | 9901 | 0 |
| D3D11Device::beginFrame | 0.000 | 0.000 | 0.000 | 0.000 | 9901 | 0 |
| D3D11Device::endFrame | 62.500 | 0.000 | 0.000 | 0.000 | 9901 | 0 |
| ImageLoader::processReadyImages | 0.000 | 0.000 | 0.000 | 0.000 | 9901 | 0 |
| ImageRenderer::render | 31.250 | 0.000 | 0.000 | 0.000 | 9901 | 0 |
| ImageRenderer::renderEntities | 0.000 | 0.000 | 0.000 | 0.000 | 9901 | 0 |
| Qt::dispatchLayout | 0.000 | 0.000 | 0.000 | 0.000 | 51 | 0 |
| Qt::dispatchPaint | 15187.500 | 15281.250 | 0.000 | 0.000 | 743510 | 0 |
| Qt::dispatchUpdateRequest | 3015.625 | 3281.250 | 0.000 | 0.000 | 4990 | 0 |
| NodeUiRenderer::getNodeTexture | 0.000 | 15.625 | 0.000 | 0.000 | 19802 | 0 |
| computeContentHash | 0.000 | 0.000 | 0.000 | 0.000 | 19802 | 0 |
| NodeLayout::getTextFields | 0.000 | 0.000 | 0.000 | 0.000 | 0 | 0 |
| MainWindow::repositionOverlayPanels | 0.000 | 0.000 | 0.000 | 0.000 | 0 | 0 |
| MainWindow::updateStatusInfo | 0.000 | 0.000 | 0.000 | 0.000 | 0 | 0 |
| MainWindow::onAutosaveTick | 0.000 | 0.000 | 0.000 | 0.000 | 0 | 0 |

For two nodes, captureGlassSurfaces occupied 38,023.517 ms of wall time but 3,218.750 ms of GUI CPU; onRenderTick inclusive CPU was 3,281.250 ms. Paint dispatch consumed 15,281.250 ms exclusive CPU and update dispatch another 3,281.250 ms exclusive CPU. Do not count waiting time as GUI execution. Other GUI work, profiler overhead and external DLL thread execution explain the residual beyond these scopes.

## Thread CPU attribution

The table includes every thread with nonzero CPU in either saved interval and the GUI thread. IDs belong to each run independently. Entries without descriptions in the baseline are deliberately left unnamed. The final run additionally resolves native thread entry modules; it cannot retrospectively prove the identity of baseline TID 30032.

| Run | TID | Description / entry module | Empty CPU ms | Two nodes CPU ms |
|---|---:|---|---:|---:|
| Before | 2316 | Thread (pooled) | 140.625 | 140.625 |
| Before | 12060 | Unnamed; no stack attribution | 15.625 | 0.000 |
| Before | 15596 | Unnamed; no stack attribution | 62.500 | 15.625 |
| Before | 16964 | Unnamed; no stack attribution | 265.625 | 296.875 |
| Before | 24684 | Thread (pooled) | 125.000 | 203.125 |
| Before | 26112 | Thread (pooled) | 156.250 | 140.625 |
| Before | 26552 | Thread (pooled) | 218.750 | 187.500 |
| Before | 26740 | Thread (pooled) | 140.625 | 140.625 |
| Before | 27232 | Thread (pooled) | 62.500 | 93.750 |
| Before | 29368 | Thread (pooled) | 140.625 | 93.750 |
| Before | 29468 | Thread (pooled) | 109.375 | 156.250 |
| Before | 30032 | Unnamed; no stack attribution | 39031.250 | 38875.000 |
| Before | 30048 | Unnamed; no stack attribution | 15.625 | 31.250 |
| Before | 30552 | GUI / Qt / D3D11 | 21515.625 | 22500.000 |
| After | 17912 | GUI / Qt / D3D11 [PromptModifier2.exe+0x34cb34] | 0.000 | 0.000 |
| After | 33148 |  [nvwgf2umx.dll+0xecd8f0] | 15.625 | 78.125 |

The final GUI thread accumulated 0 ms in both idle captures, within Windows counter resolution. All remaining CPU in the final run belongs to NVIDIA entry-module thread TID 33148: 15.625 and 78.125 ms respectively. Native DLL internals were not function-stack profiled. The process no longer drives sustained execution in GUI or background workers; Qt enters blocking event waits (14 and 11 aboutToBlock signals during the captures).

## Timers, polling and callbacks

| Owner | Schedule | Idle behavior / fix |
|---|---|---|
| Native canvas render | Previously 1 ms visible / 100 ms hidden | Replaced with a coalesced zero-delay single-shot; only invalidation or a visible time-dependent glass effect requests another frame. No FPS cap. |
| Canvas FPS status | Single-shot 500 ms after a frame | Sets idle FPS to zero once; never polls. Stats reset across long idle gaps. |
| Startup splash | 16 ms | Hidden splash previously survived the whole event loop. Destroyed immediately after initialization, destroying its animation timer. |
| ImageLoader | Previously polled every render tick | Decode workers notify on empty-to-nonempty ready queue transitions; upload stays on GUI/D3D thread. Hidden windows upload on next show. Shutdown joins workers before captured storage dies. |
| Batch service | 30,000 ms default | Runs only with nonterminal jobs; changed/submit/recovery state transitions arm it and last completion stops it. API-key change and manual refresh remain supported. |
| Comfy client | 1,500 ms default | Runs only for live remote states; queued/resume starts it, terminal/pause stops it. Submission acknowledgements and downloads keep their asynchronous callbacks. |
| Clipboard retention | 60,000 ms | Runs only if a valid unpinned entry can expire; ingestion/removal/pinning rearms or stops it. Minute cadence retained to handle wall-clock/retention changes. Clipboard acquisition remains event-driven. |
| Execution header | 50 ms | Already starts only during execution and stops/reset afterwards. Preserved. |
| Text caret | 500 ms | Already active only while editing; redrawNeeded queues a frame. Preserved. |
| Toggle / QVariant animations | 16 ms / Qt animation driver | Already stop on completion. Their redraw callbacks remain active during animation. Preserved. |
| Notifications | 200 ms expiry check while cards exist, 260/360 ms animation lifetimes | Stops when empty. GPU frames now explicitly follow reveal/reflow, hover/click and activation changes. |
| Media dock | 100 ms while playing | Stopped on pause/stop. Preserved. |
| PixFlow selection outline | 50 ms | Starts only for a visible nonempty selection and stops on empty selection/hide. Previously ran without a document/selection. |
| Main workspace autosave | 1–60 minutes | Preserved. It performs real saving and emits a completion toast; excluded from the no-animation capture window by isolated test settings, not disabled in production. |
| PixFlow autosave | 3-second single-shot after edits | Already event-driven debounce. Preserved. |
| GenerationPanel / TaskQueueModal | Configured 1,000 ms / refresh timer | No repeating start in current implementation; changes drive refresh. Not an idle poll source. |
| Tooltip dismissal | 8-second single-shot | Active only for displayed tooltip. Preserved. |
| Dictation | 50 ms recorder collection + 120-second limit | Active only during recording. Preserved. |
| Image Input preview | 180 ms one-shot after crop/frame/grid edit | Debounced, revision/document guarded; no work in idle. Preserved. |
| Tripo remote task | 2-second one-shot chains | Only while an actual generation exists; stopped by completion/cancellation and bounded polling. Preserved. |
| Shortcut discovery, tabs, queue pump, viewer cleanup | Queued callbacks / zero-delay one-shots | Triggered by show/change/task events; no self-sustaining idle loop. |
| Qt pixmap/cache and platform housekeeping | Internal QPMCache / QObject timers | Remaining idle timer activity; no paint/render/layout calls and below application CPU counter resolution. Preserved. |
| Network transfer deadlines | Typically 30-second timeout on active reply | Only for outstanding requests, not an idle polling loop. Preserved. |

Timer callback totals include native QWindowsGuiEventDispatcher timer envelopes and nested QObject dispatch; do not add them as distinct periodic sources. The final capture also contains its own completion deadline. Test-only busy waits in smoke harnesses are not production loops. Clipboard journal retries sleep for 5 ms up to five attempts only on write failure. QThreadPool workers block for jobs; no application worker spins to wait for idle work.

Glass snapshots are reused when pixels and capture position are unchanged, breaking the GPU-capture -> Qt-update -> canvas-paint feedback loop. Move/resize/show/hide invalidate visible panels; native paint/exposure, scene changes, camera wheel, text editing, async completion and notification state now request frames explicitly. A reentrancy guard prevents backdrop refresh recursively entering a frame.

## Verification and limits

Full consolidated suite: **33/33 passed**, 109.29 seconds. After final panel/notification scheduling changes: **6/6 passed**, 41.05 seconds, including all **124 node pixel contracts**, glass surfaces/rendering, notifications, native text interactions and native workspace smoke. No golden-image updates. Background protocol tests use local fixtures, not paid providers.

The native profile verification submitted 100 invalidations, observed **one queued successful frame**, checked the changed camera against GPU snapshots, then observed **zero frames after returning to idle**. The verification runs outside the measured idle intervals.

Actual D3D11 resize benchmark: stable 4x raster 34.684 ms/frame (28.832 FPS); interactive raster 6.060 ms/frame (**165.010 FPS**); full-quality restoration passed. These are two quality paths after the fix, not an invented before/after idle FPS comparison. Interactive rendering remains driven by input with no application frame-rate limit.

Perpetual visible glass shimmer intentionally continues drawing when enabled. Near-zero CPU is for the requested static visual condition; stopping a required visible animation was not used to manufacture a production improvement. Periodic autosave/retention and real background tasks can legitimately produce work outside the capture condition. Measurements describe this Windows/Qt/D3D11 machine; DLL stack attribution and unrelated running applications are outside the scoped profiler.

Reproduce current native profile (keep pointer away from the app throughout):

```powershell
.\build-jump\PromptModifier2.exe --idle-profile D:\Projects\Prompt-Modifier-v2\.build-tools\idle-repeat\report.json 60 --verify-idle-render
```

Use a new output directory for independent profile sessions. The command isolates INI settings/session and exits after both captures. Normal run.bat still launches build-jump\PromptModifier2.exe.
