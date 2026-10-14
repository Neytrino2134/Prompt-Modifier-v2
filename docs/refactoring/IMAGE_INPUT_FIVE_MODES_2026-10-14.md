# Image Input native implementation block

## Contract

Preserve persisted numeric modes: 0 Original, 1 Single Crop, 2 Multiple Frames,
3 Multiple Grid, 4 Batch. Reuse the persisted batch file list as the common source
collection and selected batch index as the active source. Existing documents and
React imports retain their fields and per-file settings.

- Original forwards every attached original path without decoding pixels.
- Single Crop applies the shared normalized crop template to the collection.
- Frames and Grid transform only the selected source.
- Batch processes every source with Crop or Grid and common or individual settings.
- Port outputs, preview results, Note references and ZIP exports use durable original
  files from ImageInputService. Thumbnail cache entries never become graph inputs.

## UI and interaction block

Provide five independent large tabs with painted vector icons and flat solid hover
colors. Default new nodes to Original, 640 x 860. Retain legacy saved sizes until
mode switching; resizing keeps sufficient room for controls and preview gestures.

Place mode controls above the preview. Add a paged attachment strip in every mode,
with Add, Paste, Clear, Remove, selection and source dragging. Multi-file drops
append all sources; Ctrl+V and Paste share browser/clipboard image materialization.

Expose Crop aspect presets, Frames add/duplicate/delete/clear and layout templates,
per-frame grid steppers, Grid templates, direct draggable dividers, gutter width
steppers, and Batch Crop/Grid, Individual, Apply All, Reset Photo and edge policy.
Edit the asset name inline through the native text controller. Settings do not open
QInputDialog windows. File selection uses the system file picker.

Provide a paged result strip for transformed modes, result dragging, Process,
Export ZIP and Send to Note. Prepare transformations and ZIP files on a worker.
Crop/Frames/Grid refresh results after a 180 ms edit debounce; do not regenerate
already prepared revisions or invalidate Batch outputs merely on source navigation.
Batch processing remains explicit. Keep the busy flag in transient node state so
saved documents cannot reopen permanently marked as processing.
Reject callbacks when the document/node identity, run token or input revision has
changed. Normal rendering and geometry gestures never perform background exports.

Correct frame dragging to update the selected frame rectangle while retaining its
grid metadata, and normalize motion against the actual fitted source rectangle.
Route Input gestures ahead of generic image dragging. Empty frame lists remain
empty after Clear; deleting the final frame is supported.

## Verification gates

- Original collection forwarding and shared-template crop of 50 sources; selected
  Grid transforms one source, preserving original dimensions and durable files.
- Independent tab hit regions and nonoverlapping layout at multiple widths.
- Native interaction checks for source selection, Batch submodes/per-file state,
  Frames drag preserving Crop/grid metadata, direct divider movement, and worker
  preparation of actual output files.
- Inline asset-name editing changes only the asset name.
- Capture and visually inspect all five node states plus Batch Crop; accept only
  intentional Image Input pixel baseline changes. Retain other rendering cases.
- Release build, complete CTest run, final local commit and actual launcher relaunch.

## Executed results

- Baseline checkpoint: `420037b`.
- Release build in `build-jump`: passed. Final log:
  `.build-tools/image-input-release-build.log`.
- Complete CTest run: 33/33 passed in 61.61 seconds, including the native window
  interactions and 124 rendering cases. Log:
  `.build-tools/image-input-final-all-tests.log`.
- Reviewed captures for Original, Crop, Frames, Grid, Batch Grid and Batch Crop.
  Accepted nine intentional Image Input baseline changes, including two new cases.
  All unrelated rendering hashes remain unchanged. Captures:
  `.build-tools/image-input-previews/` (local build artifacts).
- Kept ordinary and cropped file references at original resolution; no external
  provider requests were needed for verification.
- Relaunched the actual `build-jump/PromptModifier2.exe` used by `run.bat`.
