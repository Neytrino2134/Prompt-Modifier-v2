# Universal Data Reader, 2026-10-15

Baseline checkpoint: 90ca83c. Native C++/Qt implementation; existing 360 x 420 default dimensions retained.

## Agent execution plan (completed)

1. Inspect snapshot/state, graph input routing, typed port values, painting, pointer geometry, and serialization contracts.
2. Consolidate Data Reader payload interpretation; preserve typed runtime inputs and original image references; remove stale-state fallback when connected input becomes empty.
3. Separate painter, interaction, and shared layout modules; add adaptive text/image/combined views and bounded collection navigation.
4. Integrate passive source projection through existing redraw invalidations without running providers or adding polling; keep expensive image decoding outside UI painting.
5. Complete the whole implementation block, then run native build, graph/data contracts, live UI smoke, and pixel contracts; visually inspect redesigned UI and update only its intentional golden differences.
6. Commit locally and launch build-jump/PromptModifier2.exe. No push or external generation required.

## Behavior

- The Any input displays text, one image, image collections, and mixed text/image packets. Numeric zero, false, structured JSON, mask references and opaque provider metadata receive readable projections instead of silently becoming empty text.
- Input snapshots refresh after canvas/source invalidations. Existing image paths/output references are read; Refresh does not invoke upstream AI, run the graph, or generate crop files. Cropped Image Input results become available after that source prepares them.
- Graph execution consumes actual typed values, independently of legacy connection type labels. Data Reader publishes separate out_text and out_images values. out_data is Any: a single stream retains its runtime type; multiple text/image inputs become a combined JSON packet. Typed downstream consumers should use the matching text/image output.
- Empty connected input replaces old content. Disconnection clears previously connected content. Collection shrink clamps the selected preview. Active text selection is closed on changed input so it cannot show stale data; connected text is read-only while supporting selection/copy. Local unconnected text remains editable.
- All data, Text and Images tabs share one layout for painting and hit testing. In All data, image-only input receives the full body; mixed input shows preview plus text. All collection entries are reachable through previous/next, paged thumbnails and wheel/trackpad gestures. Wheel over the media area is consumed at collection boundaries instead of zooming the canvas.
- Actions/thumbnails use pointing-hand cursors; text uses I-beam; inactive controls/background use arrow. Disabled previous/next controls do not advertise a click. Any-port tooltip now identifies universal data. Three output sockets are 28 px apart, centered vertically on the content area; input shares their center. Minimum interactive resize is 360 x 420.
- Copy data copies text, image-reference lists, or a mixed JSON envelope. It does not copy thumbnail pixels as processing data.
- Runtime main preview and visible thumbnails use the existing asynchronous shared GPU preview/LOD pipeline. The painter reads dimensions only, and requests a bounded visible set; it never decodes the whole image collection. Original processing and outgoing paths retain source files/resolution. Legacy image consumers also receive matching imagePathA/generatedSlicePaths references.
- No new periodic timer is installed. Animation-only frames bypass payload projection invalidation; actual source/input changes coalesce through the normal event-driven frame scheduler. There are no new FPS or CPU performance claims in this change.

## Modules

- src/services/DataReaderPayload.h: runtime value projection and deterministic, cycle-guarded passive source traversal.
- src/canvas/DataReaderLayout.h: shared view, button, text, media, thumbnail, cursor and hit regions.
- src/canvas/CanvasDataReaderActions.cpp: refresh, source projection, clipboard and navigation actions, extracted from CanvasAnalysisActions.cpp.
- src/rendering/nodes/DataReaderNodePainter.cpp: flat in-node reader UI, extracted from AnalyzerNodePainter.cpp.
- GraphNodeInputs / GraphTextExecutors: typed input collection, stale-state clearing and explicit output values.
- DataReaderNodeState: persisted state plus consistent legacy reference projection.

## Validation

Final Release build and CTest: tools/build-native.ps1 -BuildDirectory build-jump -Test. **33/33 passed in 62.39 seconds**.

New graph contracts cover mixed text + two original image paths, delimiter-safe paths, reader-to-reader bundle routing, independent text/image outputs, explicit empty input, false/zero display, universal output type, and centered output spacing. Native workspace smoke covers automatic 50-reference projection, cursor behavior, next-image/wheel navigation without zoom, changed/shrunken collections, source disconnection, read-only selection and source updates during an active text session. Fixtures use repeated local images for navigation; this is functional validation, not a 50-distinct-image performance benchmark.

Visual review used real NodeUiRenderer output at 4x CPU export scale: [combined](data-reader-2026-10-15/all-data.png), [text](data-reader-2026-10-15/text.png), [images](data-reader-2026-10-15/images.png). Main rendering contract retains all 124 scenarios. Only kind-23-default and kind-23-selected SHA-256 entries changed for the authorized redesign; all other 122 cases retained their baselines. No checks were disabled.

The reader observes existing outputs, rather than promising automatic execution of arbitrary connected nodes. File fallback remains available through file_path for an unconnected reader: image files are referenced directly; text files retain the existing 16 MiB limit. Arbitrary binary files are not given a new decoder in this change.
