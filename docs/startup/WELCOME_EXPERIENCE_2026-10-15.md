# Native startup and welcome experience — 2026-10-15

- The startup splash remains responsive while native fonts and the workspace initialize. It stays visible for at least 2.2 seconds and advances through an intentionally stepped progress timeline with short pauses, named initialization phases, a function-map counter and a moving graph pulse.
- Regular launches keep the main window hidden while the splash and welcome flow runs, so the canvas cannot flash between them. The welcome surface covers the screen work area; the main window is shown only after the user chooses an action. Autosave remains gated until that choice is resolved.
- `Resume previous workspace` loads the existing native session. It is disabled when no usable session file exists.
- `Start New Canvas` resets the project, tabs, graph, history and camera to one empty default canvas.
- `API Settings` opens the API page of the shared application settings dialog. The welcome badge reads the same local Gemini, OpenAI and Tripo settings without displaying key values.
- The welcome background is painted as a lightweight native vector node graph. Its animation timer runs only while the welcome dialog is visible. Hover glow is clipped to the node under the pointer, including the lower-right node, and does not brighten the surrounding graph.
- Welcome actions use borderless flat fills and direct flat-color hover states consistent with the native node controls.
- Smoke coverage checks the stepped splash timeline, minimum duration, action controls, pointer cursor contracts, background hover state and optional screenshot capture.
