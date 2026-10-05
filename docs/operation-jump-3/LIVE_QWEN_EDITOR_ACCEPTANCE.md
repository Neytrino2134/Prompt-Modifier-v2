# Live native AI Image Editor / Qwen acceptance — 2026-10-05

- Code checkpoint: `128c97f` (Release, build-jump2).
- Entry: `ComfyWorkflowRunner --editor --run`; same ImageEditorPlan, shared queue, profile resolver and uploader as the node. Canvas interaction/visual parity was not assessed by this CLI run.
- Source: unchanged `WorFlows/image_qwen_image_2_1_image_edit_API.json` (19 API nodes).
- Server: http://127.0.0.1:8188/; GPU: NVIDIA GeForce RTX 4090.
- Original A/B uploaded under distinct content-derived names and injected into LoadImage 470 / 475.
- External prompt bound to 459:484.on_false, verified in submitted graph.
- Selected output: 461. Native queue Completed; server job `08dbe75c-0526-48f7-9d0d-f021611a10eb` Completed.
- Result: 928 x 928, 1142865 bytes, image/png.
- SHA256: `db5397ce5f79b7b8ec0b9e9c8f9988da7620234dcc671b82b99fffbdacec8049`; byte-identical to fresh server /view response.
- Original: `D:/Projects/Prompt-Modifier-v2/build-jump2/jump3-editor-live/comfy-local/originals/db5397ce5f79b7b8ec0b9e9c8f9988da7620234dcc671b82b99fffbdacec8049.png`.
- Private queue/job journals: `build-jump2/jump3-editor-live/queue.json`, `comfy-local/jobs.json`.
- Server execution: 70.34 seconds. Source models, custom nodes and workflow files unchanged.
- This proves live node-planner execution and original retrieval, not full R07/R08 UI parity, masks, recovery or every frame mode.
