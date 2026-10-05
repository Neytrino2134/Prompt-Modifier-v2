# Native Comfy workflow runner

This command-line utility validates the initial C++ protocol layer. It is not the finished canvas node UI.

Build from `D:\Projects\Prompt-Modifier-v2`:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-native.ps1 -BuildDirectory build-jump2 -Test
```

Use the new build directory because copied `build-verified` caches still refer to the previous `-Codex` checkout. The existing caches are retained.

Preflight checks the current server, registered classes and enum values including model/input-image names:

```powershell
.\build-jump2\ComfyWorkflowRunner.exe --workflow WorFlows/image_qwen_image_2_1_image_edit_API.json --output-node 461 --output-dir build-jump2/qwen-live
```

Add `--run` to submit exactly one locally journalled job. The server must already be running. Add repeated `--output-node` arguments for multiple image outputs. Configure another server using `--endpoint`.

The original exports name input images absent from the current server. For the first real run, the user explicitly authorized any test images. A private copy at `build-jump2/qwen-live/test-workflow.json` uses `qwen_image_edit.png` and `qwen-image-edit_extned_image_on_the_.png`; only the two input literals and filename prefix are changed. The original JSON files remain unchanged.

```powershell
.\build-jump2\ComfyWorkflowRunner.exe --workflow build-jump2/qwen-live/test-workflow.json --output-node 461 --output-dir build-jump2/qwen-live --run
```

The utility prints the remote job UUID and final artifact paths. `jobs.json` retains executable requests and named image metadata locally; do not commit that private journal. Originals are stored by SHA-256 without re-encoding. Client process exit does not kill the shared Comfy process or cancel other clients' work.

Resume lookup/retrieval without submitting a duplicate:

```powershell
.\build-jump2\ComfyWorkflowRunner.exe --resume JOB_UUID --output-dir build-jump2/qwen-live
```

HTTP polling is currently implemented. WebSocket node/step progress, canvas controls, shared GenerationQueue admission, uploader/mask binding and batch admission are not completed by this utility.
