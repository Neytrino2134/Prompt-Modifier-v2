# Native performance: resize, preferences and startup

Baseline checkpoint: `211c016`. Release build: `build-jump`, the executable used by `run.bat`.

During a node resize, only that node's UI raster uses a screen-dependent scale (0.75–2x instead of 4x) and a single GPU mip level. After release, focus loss or completion through undo/redo, the next render restores the 4x card and mip chain. The resize scale participates in the texture cache key. Original image layers remain full resolution. Unchanged snapped sizes skip geometry updates; changed bounds update the spatial index, and port layout runs once.

Image Input, Viewer and Output share a 256 MiB CPU cache of original pixels keyed by path, file size and modification time. Source files are never rewritten. GPU original textures are reused during resize. EXIF orientation remains consistent with each painter's existing behavior.

Preferences keep their controls and saved-value contracts, defer hidden choice cards and the shortcut editor, and reuse one dialog. Refresh blocks live writes, then updates labels/card selection without emitting preference changes. Startup registers each canonical font file/directory once and shows a styled loading surface before initialization; font loading yields between batches to paint its animation. Native main-window construction still runs on the GUI thread.

Measured on this workstation on 2026-10-14:

| Measurement | Previous rendering path | Optimized path |
| --- | ---: | ---: |
| AI Image Editor CPU raster, 30 changing sizes | 21.59 ms/frame | 4.56 ms/frame |
| D3D11 presented frames, 60 changing sizes | 36.54 ms/frame / 27.4 FPS | 6.01 ms/frame / 166.5 FPS |
| Preferences | 132.2 ms initial construction | 1.13 ms refresh |

The D3D11 comparison uses one empty 1040x700 editor at 100% zoom in the same process, with shaders warmed and actual presentation enabled. It reproduces the previous 4x raster path; it is not a guarantee for every populated workspace. Preferences timing compares construction and reuse in the new build, not old-versus-new cold opening.

Validation: all 33 CTest suites passed, including 122 pixel contracts. GPU checks confirm a single live mip level, restored full-quality mipmaps, unchanged original SRVs and no repeated source decoding. Native UI checks cover resize undo, hidden settings construction and refresh without persistent writes. A separate benchmark run passed both rendering and native workspace tests. The running app and preferences were also inspected through Windows computer use.

To repeat the measurements, build normally, then set `PM_RESIZE_BENCHMARK=1` for a verbose CTest run of `node_rendering_pixel_contracts` and `native_workspace_smoke`. Keep the environment flag out of normal launches. Timing logs are in `.build-tools/resize-benchmark-ctest.log`.
