# Node media contract and shared cache audit

## Decision

Retain the existing reference-based graph contract. Do not introduce binary image
arrays, base64 strings, QImage instances, or GPU objects into node port values.
The proposed file-reference model already matches the native execution engine.

## Existing behavior verified in source

- `PortValue::Images` contains `AssetRef` records: ID, local path, MIME type,
  dimensions, and byte count. Legacy path-only producers use the same record
  with optional metadata left empty. Routing preserves list order and filenames
  containing semicolons.
- `GraphNodeInputs` resolves image paths into A/B inputs. `ImageEditorPlan`
  constructs requests with paths; it does not decode or copy pixels. Relays and
  viewers forward references. Node state and history keep output paths.
- Image Input transforms execute on a worker and save resulting crops/slices
  through `AssetStore`. This store uses SHA-256 filenames and atomic writes.
  AI providers save returned original images locally and propagate output paths.
  Full image bytes are read at the actual processing/upload/export boundary.
- `PreviewImageCache` is a GUI-thread shared RAM cache: 64 MiB for thumbnails
  and 256 MiB for decoded originals. QImage returns use implicit sharing.
  Cache stamps include file size and modification time. `ThumbnailCache` provides
  a separate disk thumbnail cache; thumbnail paths never become processing inputs.

```mermaid
flowchart LR
    Files[Local original files] --> A[Image Input]
    A -->|Ordered file references| B[AI Image Editor plan]
    B -->|Paths selected for this request| Worker[Processing or provider upload]
    Worker --> Results[New local output files]
    Results -->|Output references| Next[Downstream nodes and history]
    Files --> RAM[Shared RAM previews and originals]
    Results --> RAM
    RAM --> GPU[Shared GPU image textures]
    GPU --> UI[Visible node previews]
```

## Implemented block

1. Defer Image Input pixel decoding until an actual crop or slice is required.
   Validate file/image headers while resolving references. Mode 0 forwards the
   original directly. Full-frame crop mode, including batch crop, also reuses the
   original path and encoded bytes. Copy batch settings once per run rather than
   copying the entire file list for each source. Preserve duplicate frame ordering when
   Include Original is enabled. Real transforms decode each source once.
2. Give original GPU layers a shared canonical-file/orientation identity rather
   than a per-node/per-slot identity. Replacing a file on repaint replaces its
   existing texture key. Raw and EXIF-oriented presentations remain separate.
   Keep original resolution and mipmaps for zoom; UI thumbnails remain separate.
3. Apply a 512 MiB soft budget to shared original GPU textures. Evict inactive
   originals by last-used frame; pin the current and preceding frame. Active
   working sets may exceed the budget to retain full-resolution rendering.
   UI cards and unrelated textures are excluded. A returning node reloads an
   evicted original even when its card fingerprint has not changed.

## Validation gates

- Prepare 50 distinct original references without pixel decoding or artifact
  directory creation; route their exact paths/order through PortValue and plan
  50 editor sequence frames offline. Check single passthrough and missing files.
- Retain existing per-file cropping, grid dividers, border dimensions, historical
  outputs, persistence and background-run cancellation checks. Actual transforms
  decode each source exactly once.
- Render 64 viewer nodes using one shared image texture plus 64 UI cards. Retain
  selection/hover/resize cache and original-resolution/mipmap checks. Exercise
  inactive eviction, previous-frame pinning and reload through a cached card.
- Run the complete Release build and registered CTest suites after the block;
  relaunch the executable used by `run.bat`.

## Explicit boundaries

- File references require the referenced local originals to remain available.
  This change does not migrate external user files into project-owned storage or
  delete files still referenced by history/documents.
- Header validation is intentionally cheaper than full stream validation.
  A corrupted pixel stream with a valid header is rejected when a consumer
  decodes it. Reference routing itself does not validate every pixel.
- Full-frame crop now preserves source encoding, metadata and animation bytes;
  an explicitly cropped/sliced output is still an encoded PNG. This is a deliberate
  original-preservation behavior change.
- Fifty source images are valid graph references, but an ordinary editor request
  retains the existing limit of 14 input images. Use sequence mode for 50 frames.
- Provider payloads may require binary or base64 image bytes over the network;
  local filesystem paths cannot substitute for a remote provider's upload contract.
- No paid provider requests are needed for these verification gates. No FPS claim
  is inferred from cache sharing alone. Existing project/clipboard formats stay valid.

## Executed verification

- Baseline checkpoint: `6a2d1b6`.
- Release build in `build-jump`: passed.
- Final complete CTest run: 33/33 passed in 47.66 seconds, including native
  workspace smoke, graph execution, image/document contracts and 122 rendering
  cases. New reference-only, shared GPU identity, eviction and reload assertions
  ran inside these suites. Logs: `.build-tools/node-assets-final-build-test.log`
  and `build-jump/Testing/Temporary/LastTest.log` (local build artifacts).
- Relaunched `build-jump/PromptModifier2.exe`: process 44592, window
  `PromptModifier2 - GPU Infinite Canvas`, Responding=True.
