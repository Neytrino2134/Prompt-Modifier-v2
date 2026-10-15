# Image Input fixed lower section — 2026-10-15

Implemented as one layout/interaction block.

- Reserve 530 logical pixels above the node's bottom padding in every mode by default. The preview remains immediately below the mode tabs and keeps its five-percent image margins. Node resizing preserves the chosen lower-section height and changes only the preview.
- Keep shared maximum-height settings slots for crop/frame/grid and batch controls. Place source and output collections side by side. Original mode uses the complete collection width and height.
- Draw only visible grid cells using the existing thumbnail cache. Original-resolution processing, exports and path-based graph payloads are unchanged.
- Keep independent source/output first-item offsets, aligned to complete rows. Wheel and fractional trackpad input scroll rows; arrows and draggable vertical scrollbars use the same limits. Saved horizontal offsets are normalized to the current grid geometry. Collection boundaries consume wheel input without zooming the canvas.
- Remove Image Input from the legacy viewer cursor and floating-action hover branches. Assign its authoritative preview/control cursor only when its shape changes. Empty thumbnail cells are not interactive.
- One horizontal divider between the preview and settings is shared by all five modes. Moving it resizes the main preview and both Input/Output image collections as one layout, and persists one common lower-section height. Single Crop, Multiple Frames and Multiple Grid use only their actual settings height, so their collections extend to the controls instead of inheriting the Batch reservation.
- Mode tabs render as large vector icons without labels. Hovering a tab opens the application tooltip above it with a mode title and functional description.
- Every processed Output panel owns a two-state result selector: `Original + processed` or `Processed only`. Single Crop follows the same contract as Frames, Grid and Batch; original files remain path references while generated crops remain original-resolution assets.
- Batch Output includes `Process all`. It runs the existing worker pipeline for every input, publishes the prepared paths into the output grid and leaves them ready for ZIP export without blocking canvas interaction.

Validation:

- Full native build and 33/33 CTest suites passed, including the actual application's native workspace and text-input smoke tests.
- 124 rendering scenarios passed after visual review and intentional baseline updates restricted to eight Image Input scenarios.
- Geometry checks cover widths 600, 640 and 1000, all five modes, separate columns, control hit targets and padded previews.
- Native interaction checks cover constant preview/lower-section geometry, repeated crop-handle hover with zero redundant CursorChange events, independent wheel/trackpad scrolling, boundary isolation, scrollbar drag/release and canvas zoom outside collections.
- Evidence: `.build-tools/image-input-layout-final-tests.log`, `.build-tools/image-input-layout-capture.log`, `.build-tools/image-input-layout-review/` (local ignored artifacts).
