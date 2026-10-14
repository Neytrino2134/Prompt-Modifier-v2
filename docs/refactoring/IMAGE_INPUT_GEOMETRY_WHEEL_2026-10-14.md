# Image Input preview geometry and wheel refinement

## Implemented contract

- Position the image window directly after the five mode tabs in every mode.
  Position all crop/frame/grid/batch template settings below that window.
- Reserve 5% of the preview window width/height on each side. Fit the unchanged
  original into the remaining viewport. Preserve original GPU texture resolution.
- Share fitted-image and frame/divider hit geometry between hover and press.
  Use diagonal cursors at corners, vertical/horizontal cursors along edges and
  editable dividers, a move cursor inside crop/frame regions, and a drawing cursor
  on empty Frames areas. Original mode advertises image dragging rather than editing.
- Route wheel events over Image Input source/result strips into their independent
  reference-list offsets. One wheel notch advances one item; pixel deltas accumulate
  for trackpads. Consume events at both list boundaries and for short/empty lists.
  Keep wheel accumulation transient and keep normal canvas zoom outside the strips.
- Use the padded fitted source rectangle for gesture deltas; thumbnails and paths
  remain preview data and graph references respectively. Do not decode source
  pixels to determine cursor geometry.

## Verification

Cover tab/image/settings ordering, 5% margins and cursor shapes across modes and
multiple widths in rendering contracts. Exercise native cursor dispatch, source
and result wheel routing, boundaries, trackpad fractions and ordinary canvas zoom.
Retain actual frame/divider drag and original-resolution output preparation checks.
Review new Image Input captures and accept only intended Input pixel changes;
preserve every unrelated rendering baseline. Build Release, run complete CTest,
commit the block and relaunch the executable used by run.bat.

## Executed results

- Baseline checkpoint: `38de86d`.
- Release build in `build-jump`: passed.
- Complete CTest: 33/33 passed in 46.84 seconds; 124 rendering cases retained.
  Native checks confirmed padded frame/divider gestures, cursor dispatch and wheel
  isolation for source/results, boundaries and trackpad input.
- Visually reviewed Frames and Batch captures with controls below the preview.
  Updated eight intentional Input pixel hashes; unrelated cases remain unchanged.
- Logs: `.build-tools/input-geometry-wheel-final-build.log`,
  `.build-tools/input-geometry-wheel-final-tests.log`; captures:
  `.build-tools/input-geometry-wheel-previews/` (local build artifacts).
- Relaunched `build-jump/PromptModifier2.exe`, the executable used by run.bat.
