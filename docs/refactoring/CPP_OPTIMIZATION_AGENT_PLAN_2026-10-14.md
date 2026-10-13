# Prompt Modifier 2 — executable C++ optimization/refactoring plan

## Execution contract

Audience: an implementation agent. Execute the work; this is not a proposal awaiting approval. Repository: `D:/Projects/Prompt-Modifier-v2`. Baseline: `b0fed5c`. Native stack: C++20, Qt 6.8.2, D3D11, embedded PixFlow. Launcher output: `build-jump/PromptModifier2.exe`. Do not modify the separate React/Electron application or the excluded PixFlow reference repository.

Process complete responsibility blocks without compiling/testing between individual edits. At each block boundary: inspect the complete diff, configure/build Release, run the relevant existing contracts plus native workspace tests, repair integration failures, then commit the entire block. Run the full suite after the final block. Keep recovery checkpoints local; do not push. Force-close only the repository's application executable when it prevents linking, and relaunch the final build.

Preserve public APIs, QObject ownership, signal routing, undo transaction boundaries, document schemas, model IDs, keyboard shortcuts, UI geometry and original image bytes/resolution. Preserve the previous resize optimization: screen-sized live UI raster, full-resolution independent originals, restored 4x raster/mipmaps after a gesture. No live API requests or credential work is required. Never print stored keys. Do not replace existing tests/baselines with weaker ones.

## Inventory and prioritization

The complete lexical inventory covers 506 C++ source/header/test files and 78,788 lines. Source: `CPP_CODE_AUDIT_2026-10-14.json`; repeat with `node tools/refactoring/code-audit.mjs`. Inspect every subsystem using the inventory, build registration and call-site searches. A lexical inventory is not an AST or proof of behavior.

Prioritize mixed responsibilities and event/render hot paths rather than file length alone. Target ordinary implementation units around 150–400 lines; allow justified larger declarations, domain algorithms and resource tables. Do not introduce inheritance, interface layers, generic registries or one-method files solely to meet a line limit. Mechanical method moves must preserve their bodies; compare inventory hashes before/after. Dispatcher/kernel changes require explicit contract validation. Format touched implementation blocks for readable control flow and naming.

## Block A — application, preferences and embedded editor

1. Separate native workspace/project persistence from generation-result reconciliation and smoke verification.
2. Split the 874-line native workspace verifier into named domain stages with explicit shared state and cleanup lifetimes; retain all diagnostics and fixture behavior.
3. Split settings orchestration, page construction and persistence/live application. Keep deferred cards/editor construction and cached-dialog refresh intact. Identify redundant settings writes and avoid global canvas invalidation when unrelated values change.
4. Separate application UI construction/wiring into header/document actions, generation panels and canvas tools/docks where dependency boundaries permit.
5. Split embedded PixFlow `ui/MainWindow.cpp` (1,265 lines) into commands, toolbar/widget construction, canvas/dock wiring and document/clipboard actions. Move local tool-button paint classes to focused private implementation units. Do not duplicate custom-widget definitions in every translation unit.
6. Update every affected CMake source list, including embedded-editor tests.

Gate A: build all targets; native workspace/text-input smoke, PixFlow integration/core, shortcuts, catalog, notifications and rendering contracts. Commit after the entire block passes.

## Block B — canvas input, menus and geometry

1. Split pointer move/press/release dispatch into gesture updates, connection routing, node-control/header dispatch and hover feedback. Preserve priority, handled/unhandled returns, cursor state and single-command undo behavior.
2. Split node menus into generation choices, prompt/provider/library menus, node creation/context menus and connection quick-add.
3. Separate text/IME lifecycle, registered shortcuts, key dispatch and viewport wheel/navigation behavior.
4. Separate Image Input body routing into preview/media operations and transform/grid/batch controls; extract Image Editor and Batch body subflows at existing domain boundaries.
5. Review spatial queries, repeated port-layout work and no-op geometry/cache invalidations. Change only evidenced hot-path redundancies. Keep smart-guide snapping and original-media drag/export semantics.

Gate B: build after all transfers; selection, undo/redo, in-node editing, image/document contracts, native smoke and pixel contracts. Repeat the existing resize benchmark. Commit the complete block.

## Block C — rendering, execution and storage

1. Split ImageRenderer frame orchestration, entity/node drawing, selection/guides and glass/notification overlays; keep D3D binding/presentation order.
2. Split text-family painters and large Image Input/Image Editor painters into semantic panel helpers with explicit paint context, shared layout and clipping state. Do not change raster baselines for a readability-only move.
3. Review all remaining services, graph executors, queues, batch transport, codecs, original/preview caches and PixFlow storage/clipboard code. Separate remaining mixed implementations at method boundaries; retain existing focused files.
4. Optimize repeated per-frame derived allocations or scans only when equivalent behavior is demonstrable. Avoid global caches without invalidation/ownership rules. Never infer runtime gains from smaller source files.
5. Review NodeEntity declarations and shader/icon tables; retain cohesive API/data tables or split into clear data resources when this materially reduces edit/build coupling.

Gate C: full Release build; renderer/GPU originals, glass, selection, graph/image/document, queue, batch HTTP, persistence and native suites. Repeat benchmark, compare full-quality pixel hashes, record actual limitations. Commit the complete block.

## Block D — build/test organization and recovery records

1. Split oversized contract runners into domain test modules while keeping every original check and diagnostic. Keep one QApplication per test process and correct fixture scopes.
2. Move source-family lists out of the top-level CMake file into a focused include when useful. Keep test/source variables defined before use and register every new translation unit in all consumers.
3. Remove obsolete includes/support dependencies from touched units; inspect all audited but unchanged subsystems and record retain/split/optimize rationale by area.
4. Generate the final inventory and method-transfer report. Account explicitly for removed/moved/changed methods. Mark each block completed only with build/test evidence and a commit; leave any unresolved item visible.
5. Run `git diff --check`, Release build and all existing CTest suites once the whole block is complete. Relaunch the exact executable used by `run.bat`. Record benchmark conditions and do not claim live provider/UI coverage that was not exercised.

## Completion artifacts

- This English agent plan, updated with block status and commits.
- Before/after source inventories and method-transfer evidence.
- Concise execution report with subsystem review decisions, file/function size changes, measured optimizations, verification and remaining exceptions.
- Local baseline and completed-block commits; clean working tree and final launched executable.

## Execution state

- Inventory: complete; 506 files / 78,788 lines / 1,876 detected function definitions.
- A: completed. Release build passed; all 33 suites passed (native workspace required one repeat after an external Windows foreground change). Runtime settings no-op regression is covered. See .build-tools/refactor-block-a.log and refactor-block-a-native-retry.log.
- B: completed. Pointer/key dispatch, menus, Image Input/Editor and Batch handlers transferred as one block; Release and all 33 suites passed. Commit A: fe7cfce. Log: .build-tools/refactor-block-b.log.
- C: completed. Release and all 33 suites passed, including unchanged 122 pixel cases and original GPU layers. Component hashing avoids growing strings; benchmark measured 38.53 -> 22.81 us/call. Benchmark-only native rerun captured FPS but later encountered external foreground interference; isolate that diagnostic in D. Commit B: 36ab23a. Logs: .build-tools/refactor-block-c.log and refactor-block-c-benchmark.log.
- D: completed. CMake/source dependencies and nine contract stages verified; final Release/full CTest 33/33 passed. Final sequential measurements: fingerprint 58.68 -> 23.59 us/call; D3D resize 28.6 -> 167.2 FPS. Lexical audit accounts for all 1887 recognized baseline definitions and all 1900 diagnostic string arguments. See CPP_REFACTOR_EXECUTION_2026-10-14.md.
