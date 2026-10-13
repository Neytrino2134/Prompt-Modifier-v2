# Native C++ refactor execution record — 2026-10-14

Baseline: `b0fed5c`. Plan/inventory checkpoint: `75225f2`. Build output: `build-jump/PromptModifier2.exe`, matching `run.bat`.

## Completed responsibility blocks

| Block | Result | Commit |
| --- | --- | --- |
| A: application/preferences/editor | Workspace persistence, generation reconciliation, native smoke stages, UI construction, settings pages/persistence, PixFlow window responsibilities and private tool-button factories separated. Unchanged settings skip writes/global preference callbacks; non-appearance changes skip canvas traversal. | `fe7cfce` |
| B: canvas input/menus | Ordered move/press/key dispatch, gestures, header actions, menu families, Image Input/Editor panels and Batch Prepare columns separated. Batch handlers share one state/geometry context. No-op move/crop updates skip invalidation. | `36ab23a` |
| C: rendering/services | D3D frame/entity/selection/overlay responsibilities, input/editor paint panels, text painters, GLB primitives/parser/preview, clipboard items/storage and SVG/HLSL resources separated. Cache fingerprints hash borrowed components directly; file-backed previews reuse original pixels. | `7deab0a` |
| D: build/contracts/dependencies | Contract runner split into nine stages with durable shared fixtures; text editing tests split by domain. Source groups and test registration moved into CMake includes. Window declarations use forward declarations; complete UI types stay in implementation units. Repo formatting configuration and repeatable audit/transfer tooling added. | `012874e` |

Compilation/testing occurred after each complete block. Integration failures were repaired at the block boundary. All four block gates eventually passed every one of the 33 existing suites. The last full run passed 33/33 in 50.52 seconds, with 122 unchanged rendering cases. One native foreground test in A and the extra benchmark run in C encountered another desktop window taking focus; A passed on repeat, and the final ordinary native smoke passed with every original stage enabled.

## Source sizes and retention decisions

The initial inventory contained 506 C++ files / 78,788 lines. The final inventory contains 606 files / approximately 84,000 lines. Growth comes from formatting dense statements, explicit contexts and separate translation units/includes. Actual implementation moves retain functionality; line count is not a performance measurement.

| Original unit | Before | Final responsibility |
| --- | ---: | --- |
| `MainWindowWorkspace.cpp` | 1,275 lines | Workspace serialization/loading; generation results, project files and named smoke stages live separately. |
| PixFlow `ui/MainWindow.cpp` | 1,265 | Editor lifecycle; commands, header, toolbar, panels, documents, clipboard and tool-button drawing live separately. |
| `CanvasPointerMove.cpp` | 860 | Ordered gesture/hover dispatch. |
| `CanvasPointerPress.cpp` | 812 | Press priority and selection dispatch. |
| `CanvasKeyboard.cpp` | 793 | Text-first key translation and control/selection/creation dispatch. |
| `ImageRenderer.cpp` | 726 | Frame/lifecycle/grid orchestration. |
| `ImageContractTests.cpp` | 1,071 | Argument routing, QApplication and ordered contract stages. |
| `CMakeLists.txt` | 778 at baseline | Toolchain, library/application lifecycle, deployment and includes for manifests/tests. |

Subsystem review decisions:

| Area | Disposition/rationale |
| --- | --- |
| `src/app` | Split the mixed window/settings/editor units; retain focused dialogs, header/dock construction and Windows frame/tray integration. Remaining 500-line UI construction units have bounded domain methods and are explicit exceptions to the preferred size range. |
| `src/canvas` | Split input dispatch and node action responsibilities; retain NodeEntity's coherent public data API and existing factory/layout families. Keep gesture priority and undo boundaries. |
| `src/rendering` | Split execution passes and semantic painter panels; keep shader/SVG programs as data resources. Preserve original image layers, clipping, D3D binding order and pixel output. |
| `src/services` | Split mixed GLB load/render responsibilities; review provider/queue/batch/cache call sites and retain already separated execution/transport/journal families. No live network/credential changes are required. |
| `src/core` | Retain the already separated typed state codecs and schema ownership; existing state/serialization contracts cover them. |
| `src/serialization` | Retain existing native/React/clipboard codecs. React import is a cohesive transactional algorithm; changing traversal/edge precedence requires separate behavior design. |
| `src/commands` | Retain existing command interfaces and composite/single-gesture semantics. |
| `src/pixflow` | Split window/clipboard implementation; retain domain layer/tool/selection/storage units. Their Qt ownership, raster operations and native capture flows remain under existing tests. |
| `src/document`, `src/ui` | Preserve legacy compatibility code after inventory/call-site review. Deletion requires a separately established usage boundary. |
| `src/debug`, `src/main.cpp` | Retain diagnostics; add a dedicated resize-only benchmark route with truthful output and no desktop clipboard/foreground fixtures. |
| `tests` | Preserve original checks, split oversized runners and make shared fixture/callback lifetimes explicit. Release text-editor assertions remain enabled. |

Connection/graph scans were reviewed and retained where indexing would change the existing unordered edge traversal/duplicate-input behavior. The native clipboard/capture verifier retains one larger cleanup scope to keep its temporary clipboard, windows and observers alive together. The icon table and NodeEntity header are cohesive data/API exceptions. These are recorded retention decisions, not uncompleted block gates.

## Transfer and contract evidence

`CPP_TRANSFER_REPORT_2026-10-14.json` compares the baseline against the final tree with comments/formatting removed while preserving C++ literal bytes:

- 1,887 original definitions recognized by the final lexical parser; none missing.
- 1,869 token-equivalent bodies; 151 of them moved to another translation unit.
- 18 recognized bodies changed deliberately: ordered dispatch/orchestration, extracted factory calls, settings no-op logic, raster panel dispatch, shader-source names, preview caching and texture cache key construction.
- All 1,900 unique string arguments found in `check`/`fail`/`assert` calls remain present.

The earlier parser recognized 1,876 definitions; the final parser additionally accepts clang-format's pointer/reference return spacing. Free functions outside the documented paint/test pattern and inline class methods are outside the method comparison. `computeContentHash` is intentionally optimized and covered by direct/cache/GPU regression tests and the benchmark. Lexical transfer evidence complements compiled contracts; it is not a formal semantic proof.

## Final measured results

Sequential measurements after the final build:

| Measurement | Reference path | Optimized path |
| --- | ---: | ---: |
| Fingerprint, 128 properties × 256 bytes, 5,000 changing-header calls | 58.68 µs/call | 23.59 µs/call (2.49× faster) |
| Empty Image Editor CPU raster, 30 changing sizes | 21.47 ms/frame, 4x | 4.67 ms/frame, 1x |
| Native D3D11 presentation, 60 changing editor sizes at 100% zoom | 35.02 ms/frame / 28.6 FPS | 5.98 ms/frame / 167.2 FPS |

The D3D comparison repeats the earlier 4x rendering path in the same executable; it is not a promise for every populated project. Measurements vary with desktop/background load. The final pure benchmark passed quality restoration; the independent renderer run passed all 122 pixel cases. The earlier resize improvement remains verified after the broad refactor.

Evidence logs (ignored local artifacts): `.build-tools/refactor-block-a.log`, `refactor-block-a-native-retry.log`, `refactor-block-b.log`, `refactor-block-c.log`, `refactor-block-d.log`, `refactor-final-render-benchmark.log`, `refactor-final-native-benchmark.log`.

## Agent continuation/reproduction

Build with `powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-native.ps1 -BuildDirectory build-jump -Test`. Repeat inventory/transfer verification with `node tools/refactoring/verify-refactor.mjs b0fed5c`. For fingerprint/raster timings, set `PM_RESIZE_BENCHMARK=1` and run verbose CTest for `node_rendering_pixel_contracts`. For isolated native timings, run `PromptModifier2.exe --smoke-test --resize-benchmark-only` from `build-jump`. Keep benchmark flags out of normal launches. Never update pixel baselines to conceal a regression.

Final launch confirmed: repository executable opened its native workspace window and reported Responding=true. Implementation commit: 012874e. No remote push was performed.
