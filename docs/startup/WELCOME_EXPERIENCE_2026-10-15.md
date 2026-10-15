# Native startup and welcome experience — 2026-10-15

- The startup splash uses smoothstep interpolation between progress checkpoints with short plateaus, followed by a smooth 250 ms completion. A precise 16 ms animation timer drives both the bar and a slower constant-distance graph pulse (4.2 second traversal). The graph has extra space below the status text.
- Regular launches construct the canvas under the splash. The welcome is a child QWidget over the entire application client area, shown together with the main window and resized with it. It never creates a separate full-screen dialog. Autosave remains gated until the welcome choice is resolved.
- `Resume previous workspace` loads the existing native session. It is disabled when no usable session file exists.
- `Start New Canvas` resets the project, tabs, graph, history and camera to one empty default canvas.
- `API Settings` opens the API page of the shared application settings dialog. The welcome badge reads the same local Gemini, OpenAI and Tripo settings without displaying key values.
- The welcome background is painted as a lightweight native vector node graph. A precise 16 ms timer runs only while the overlay is visible; each wire has a slow pulse with a 7 second traversal. Hover glow is clipped to the node under the pointer. Wires and the outer border explicitly use no brush, preventing implicit polygon fills. Decorative labels pass pointer events through to all six background nodes.
- The welcome uses the embedded application icon, the Prompt Modifier 2 title, and controls to minimize, maximize or close the containing application window.
- The Windows executable uses the GUI subsystem, so normal launches do not create a console window. Diagnostic commands and CTest continue to use process exit codes and redirected output.
- Welcome actions use borderless flat fills and direct flat-color hover states consistent with the native node controls.
- Smoke coverage checks smooth monotonic progress with pauses, minimum duration, child-overlay ownership, application icon, action controls, pointer cursor contracts, all six hover hit regions, unchanged distant background pixels, and optional screenshot capture.
