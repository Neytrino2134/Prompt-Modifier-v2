# Prompt Modifier v2: 1:1 Native Architecture & Migration Master Plan
> **Target**: 100% feature-complete, pixel-faithful 1:1 recreation of the Electron/React application (`prompt-modifier-0.2.9-electron-css-vite`) on top of a ultra-high-performance native C++20 + Qt 6.8 + Direct3D 11 engine.

---

## 1. Executive Summary & Architecture Paradigm

### 1.1 Objective
Transform the previous React/Vite/Electron prototype into a production-grade native Windows application with **identical UI/UX, identical visual styles, identical node workflows, and complete feature parity**, powered by:
- **Direct3D 11 GPU Infinite Canvas**: 120+ FPS rendering of thousands of nodes, smooth Bezier curves, animated wire flow pulses, hardware-accelerated pan/zoom, and instant texture uploads.
- **Qt 6.8 Native UI Framework**: Rich, smooth interactive controls embedded directly into node bodies on the canvas (text areas, sliders, drop zones, model dropdowns, tabs, color pickers, and toolbars).
- **Asynchronous AI Pipeline Engine**: High-throughput REST and streaming client for Google Gemini 2.0 Flash / Pro, Imagen 3, OpenAI, and Tripo3D with automatic task queueing, batch execution (-50% cost mode), and inpainting/outpainting mask rendering.

```mermaid
flowchart TD
    subgraph UI_Shell [Native UI Shell & Chrome]
        AppHeader["AppHeader (3-Row Unified Titlebar)"]
        TabsBar["TabsBar (Multi-project tabs)"]
        StatusLine["Dual-Mode Live Status Line (Queue + Batch API)"]
        LeftTools["Left Tools Floating Panel (V, C, S, R, G)"]
        BottomDock["Bottom Node Dock (Catalog & Quick Add)"]
        ViewControls["View Controls Floating Bar (Zoom, Frame, Style, Grid)"]
        BottomMedia["Bottom Media Player Dock"]
    end

    subgraph GPU_Engine [Direct3D 11 GPU Canvas Engine]
        D3DDevice["D3D11Device & SwapChain"]
        SpatialIndex["R-Tree Spatial Index & Frustum Culler"]
        WireRenderer["Cubic Bezier & Flow Particle Renderer"]
        NodeUIRenderer["QGraphicsProxy / Native Widget Surface Engine"]
        TextureManager["GPU Texture Cache & Async Image Loader"]
    end

    subgraph Core_Services [Background Engine & Network]
        GeminiClient["Gemini & Imagen 3 AI Client"]
        QueueManager["Real-time Task Queue & Batch API Manager"]
        ProjectSerializer["Project Storage & Session Auto-Saver (.PMP/.PMC)"]
        AudioService["Sound Notification & SFX Engine"]
    end

    UI_Shell --> GPU_Engine
    GPU_Engine --> Core_Services
```

---

## 2. Full UI Shell & Window Chrome Specification (1:1 with Electron)

### 2.1 Frameless Modern Glass Header (`AppHeader` - 3-Row Layout)
The main window features a frameless dark header with dynamic background animations and theme adaptation:

1. **Row 1: Application Title & Global Actions**
   - **App Logo & Glowing Title**: `Prompt` (white) `Modifier` (cyan `#00d2ff` with glow) + Version badge (`v0.2.9`).
   - **Top Quick Actions**:
     - 🌐 **Language Selector**: Instant toggle between Russian (RU) and English (EN) with live translation of all strings.
     - ❓ **Help & Documentation**: Quick guide popover with shortcuts, workflow tips, and node directory.
     - 🧹 **Clear Unused Cache**: Frees full-size image VRAM and temporary buffers.
     - ⚙️ **Settings (`Ctrl+K`)**: Modal dialog with full configuration (API keys, Appearance, Autosave, Cloud, Models, Sound, Tray).
   - **Center Mode Pill Switcher**:
     - Seamless toggle between **⚡ Realtime Direct Mode** and **📦 Deferred Batch API Mode (-50% cost)** with animated switch thumb and badge counter.
   - **Right Quick Tools & System Menu**:
     - 📊 **Status Bar Toggle**: Shows/hides Row 2 (Task Queue / Batch status).
     - 📜 **Generation History & Stats**: History drawer with token usage, thumbnails, and timings.
     - 📋 **Task Queue Drawer (`Ctrl+T`)**: Active jobs list with live progress indicators.
     - 🎨 **Theme Palette Dropdown**: 12 custom color themes (Neon Cyberpunk, Midnight Blue, Obsidian, Emerald Matrix, Deep Violet, Solarized Dark, Slate Minimal, etc.).
     - 🌌 **Panel Background Effect Dropdown**: Procedural Cyber Grid, Animated Bubbles, Gradient Pulse, Static Glass.
     - 🖱️ **Cursor Skin Dropdown**: Cyberpunk Cyan, Neon Gold, Minimal Glow, Classic.
     - ⛶ **Fullscreen (`F11`)** & 🔄 **Reload/Reset Project**.
     - 📌 **PIN (Always-on-Top)** toggle button with active cyan glow.
     - 🗕 🗖 🗙 **Frameless Window Controls** (Minimize, Maximize/Restore, Close with "Save & Exit" prompt).

2. **Row 2: Dual-Mode Live Task Queue & Batch API Status Line (Collapsible)**
   - **Realtime Queue Section**:
     - Live indicator with pulse dot, running count, queued count, completed count, error count.
     - Active task preview snippet: `[Node Title]: prompt text...`
   - **Deferred Batch API Section**:
     - In-progress package count, total frames, download-ready items, manual server poll button (`🔄 Poll Now`).
   - **Auto-Save Countdown Pill**:
     - `Auto-save: 30s` countdown, `Saving...` animated pulse, and `Saved` emerald status.

3. **Row 3: Navigation Toolbar, Multi-Project Tabs & Performance Telemetry**
   - **Toolbar Actions**:
     - ⮌ **Expand / Collapse Toolbar**.
     - 🏠 **Home / Welcome Screen**.
     - 🔄 **Reset Canvas View**.
     - 🗑️ **Clear All Canvas Content**.
   - **Multi-Project Tabs Bar (`TabsBar`)**:
     - Tab switching, `+` Add new tab, Tab double-click rename, Tab close, and drag-and-drop reordering.
     - Individual canvas state, camera position, and history per tab.
   - **Sliding Notification Bar**: In-app toast alerts for network events, downloads, and warnings.
   - **Telemetry Section**:
     - `System Status`: Idle / Processing / Saving.
     - `Execution Timer`: `0.00s` high-precision stopwatch for active AI generations.
     - `Live FPS Counter`: Real-time hardware rendering framerate.
     - `Debug Console`: Error log drawer with badge counter.

---

## 3. GPU Infinite Canvas & Overlay Control Systems

### 3.1 Direct3D 11 GPU Canvas Engine
- **Infinite Pan & Zoom**: Smooth mouse wheel zooming centered at the cursor (10% to 300%) and Middle-Mouse / Space+Left-Drag panning with momentum.
- **Background Grid Pattern**: High-performance procedural dot-grid (`radial-gradient(hsla(215, 14%, 34%, 0.5) 1px, transparent 1px)`) with dynamic mip-level fade.
- **Cubic Bezier Connection Splines**:
  - Hardware tessellated cubic Bezier curves connecting node output ports to input ports.
  - Directional animated pulse dashes indicating data flow when processing.
  - Port snapping with color-coded compatibility indicators (Text: Cyan `#38bdf8`, Image: Emerald `#34d399`, Character: Purple `#c084fc`, Video: Amber `#fbbf24`, Audio: Pink `#f472b6`).
  - Wire style switcher: **Curved Spline**, **Orthogonal (Right-Angle)**, and **Straight Line**.
- **Interactive Tools**:
  - `V` (Select & Move): Drag single or multiple nodes, select via click or box marquee.
  - `C` (Cutter Tool): Red laser cutter line to instantly slice and sever connection wires.
  - `S` (Marquee Selection): Rubber-band rectangle selection with modifier keys (Shift for add, Ctrl for toggle).
  - `R` (Reroute Dot): Adds compact reroute points to organize long wires.
  - `G` (Group Nodes): Creates colored visual bounding boxes around selected nodes with title and collapse toggle.

### 3.2 Floating Control Panels
1. **Left Tools Floating Panel**:
   - Vertical toolbar with tool icons (`Select`, `Cutter`, `Marquee`, `Reroute`, `Group`, `Lock/Pin`).
   - Active tool highlight and keyboard shortcut badges.
2. **Bottom-Left View Controls Bar**:
   - Zoom out `-`, Zoom slider (`10% - 300%`), Zoom in `+`, `1:1` Reset zoom, `Frame All` (`F`), `Snap to Grid` toggle, `Wire Style` selector, `Save Project`, `Load Project`, and `Clear Canvas`.
3. **Bottom Node Dock & Catalog**:
   - Grouped node category buttons (`Input`, `Processing`, `Character`, `Output & Edit`, `AI & Video`, `3D & Utilities`).
   - Quick Add Search (`Space` or Right Click on empty canvas): Fuzzy-search popover to quickly insert any node type.
   - Generation Catalog popover with searchable prompt presets and saved cards.
4. **Bottom Media Player Dock**:
   - Universal media preview bar with audio waveform visualizer, playback timeline scrubber, loop toggle, and volume control for generated video/audio nodes.

---

## 4. Complete 1:1 Node Suite (24 Node Types + Interactive Canvas UI)

Every node on the canvas renders directly with its rich controls, header bar with action buttons, status badges, and input/output handles:

```
+---------------------------------------------------------------------------------+
|  [Icon] Node Title                          [Mini-App] [Preset] [Menu] [X]      |
+---------------------------------------------------------------------------------+
|  (Input Handles: Text, Image, Data...)                                          |
|                                                                                 |
|  [ Interactive Canvas Widgets: TextAreas, Drop Zones, Sliders, Dropdowns ]      |
|  - Image Slot A (Drop / Paste / Browse / Thumbnail Preview / Mask Editor)       |
|  - Image Slot B (Reference / Style / Target)                                   |
|  - Aspect Ratio Selector (1:1, 16:9, 9:16, 4:3, 3:4, 21:9)                      |
|  - Resolution Selector (1K, 2K, 4K)                                             |
|  - AI Model Selector (Gemini 2.0 Flash, Imagen 3, Nano Banana, GPT-4o)          |
|  - Interactive Inpainting & Outpainting Mask Controls                           |
|  - Live Progress Bar & Status Pill                                              |
|                                                                                 |
|  (Output Handles: Text, Image, Sequence, Data...)                               |
+---------------------------------------------------------------------------------+
```

### 4.1 Detailed Node Directory & Capabilities

| # | Node Type | Purpose & In-Node Interactive Canvas Controls |
|---|---|---|
| 1 | **Image Editor (Flagship)** | Dual image slots (Slot A & Slot B), Inpainting brush editor modal, Outpainting expand controls, Aspect ratio buttons, Resolution dropdown, Model selector, Sequenced prompt table, Live progress bar, and Output gallery. |
| 2 | **Text Input** | Multi-line syntax-highlighted prompt editor, Word Bank tag suggestions, Character counter, Token estimator, Copy/Paste buttons, and Preset loader. |
| 3 | **Image Input** | Drag-and-drop zone, Clipboard paste, File browser, High-res thumbnail preview, EXIF metadata inspector, and Image crop tool. |
| 4 | **Prompt Processor** | Gemini-powered prompt enhancer, Style modifier selector, Negative prompt manager, Dynamic tag injector, and Prompt weight tuner. |
| 5 | **Image Output** | Large high-fidelity render preview, Imagen 3 generation trigger, Aspect ratio picker, Auto-save toggle, Export to PNG/WebP/JPG, and Fullscreen viewer button. |
| 6 | **Media Viewer** | Multi-format image/video/audio player with pan & zoom, playback scrubber, loop controls, and comparison slider (Before/After). |
| 7 | **Character Card** | Multi-character sheet editor, Avatar upload, Personality traits, Appearance tags, Visual reference slots, and Character catalog export (.CHAR). |
| 8 | **Character Generator** | Generates consistent multi-angle character reference sheets (Front, Side, 3/4, Back) based on character traits and seed locking. |
| 9 | **Character Analyzer** | Vision AI extraction of character features (hair, clothing, facial traits, style) into reusable prompt tags and character cards. |
| 10 | **Pose Creator** | Interactive 2D skeletal mannequin rig (OpenPose compatible) with draggable joints, preset poses (standing, running, action, portrait), and skeleton export. |
| 11 | **Image Analyzer** | Multimodal Gemini Vision deep analysis: prompt reverse-engineering, color palette extraction, composition tags, and lighting analysis. |
| 12 | **Translator** | Multi-language bi-directional translator (RU, EN, JA, ZH, ES, DE, FR, etc.) with prompt terminology preservation and auto-detection. |
| 13 | **Gemini Chat** | Conversational AI assistant node with chat history bubble log, system instruction field, streaming response support, and output branching. |
| 14 | **Prompt Sequence Editor** | Matrix list of prompt variations, batch parameters (seeds, CFG, steps), dynamic template variable replacements (`{style}`, `{subject}`). |
| 15 | **Image Sequence Generator**| Batch generator for frame sequences, storyboard generation, GIF/APNG export, and automatic sequential chaining. |
| 16 | **Video Prompt Processor** | Specialized video prompt structuring for Sora, Runway Gen-3, Luma Dream Machine, and Kling AI (camera motion, frame rate, lighting tags). |
| 17 | **Video Output** | Video playback canvas, frame-by-frame export, MP4/WebM downloader, and duration/fps metadata readout. |
| 18 | **Video Editor** | Multi-track timeline editor with video/audio clips, trimming handles, waveform display, and transition overlays. |
| 19 | **3D Generation Node** | Text-to-3D and Image-to-3D generation client (Tripo3D API) with interactive 3D model viewport (glTF / OBJ viewer) and mesh download. |
| 20 | **Data Reader** | Universal JSON / CSV / TXT parser for importing external datasets, prompt lists, and batch parameters. |
| 21 | **Data Protection / Sanitizer**| Filters sensitive prompt tokens, watermarks, PII, and API key leak safeguards before network submission. |
| 22 | **Script Generator** | Multi-scene screenplay and video script writer with automatic shot breakdown and image prompt extraction. |
| 23 | **Script Viewer** | Formatted screenplay reader with scene breakdown, speaker badges, and shot-by-shot generation triggers. |
| 24 | **Note & Reroute Dot** | Rich Markdown sticky notes with color themes + Compact reroute nodes with direction flip (`LR` / `RL`). |

---

## 5. Flagship Inpainting & Mask Editor Modal (`ImageEditorModal`)

An exact native modal matching the React Inpainting Canvas:
- **Canvas Viewport**: High-DPI zoomable and pannable image editing surface.
- **Brush & Eraser Tool**: Adjustable brush size slider, softness/hardness slider, opacity control, and clear mask button.
- **Mask Modes**:
  - `Inpaint`: Paint area to replace with text prompt.
  - `Outpaint`: Expand canvas boundaries with custom padding and fill direction (North, South, East, West, All).
  - `Erase & Restore`: Alpha channel restoration.
- **Live Multimodal Preview**: Instant submission of base image + mask payload to `gemini-2.0-flash-exp` with live return stream.

---

## 6. Complete Dialogs & Auxiliary Systems

1. **Settings Dialog (`SettingsDialog`)**:
   - `API Keys`: Google Gemini API Key, OpenAI API Key, Tripo3D API Key, Custom Endpoint URL, live ping test button.
   - `Appearance`: Theme selector, Panel animation style, Cursor skin, Wire spline styling, Hover highlight toggles.
   - `Autosave & Storage`: Autosave interval slider (10s - 300s), default export directory chooser, thumbnail cache limit.
   - `Models & Parameters`: Default model selection, safety filter thresholds, temperature, Top-P, seed presets.
   - `Sound & Haptics`: Sound effects on task completion, generation error sound, volume sliders.
   - `Cloud & Backup`: Project auto-backup, Google Drive sync integration.
2. **Full-Resolution Image Viewer Modal (`ImageViewer`)**:
   - Double-click any image node/slot to open full-screen lightbox with pan, zoom (100% - 1600%), pixel inspection, copy to clipboard, and lossy/lossless download.
3. **Generation History & Statistics (`StatisticsModal` / `HistoryPanel`)**:
   - Visual gallery of all previous generations with timestamps, prompts, models used, duration, and "Restore to Canvas" button.
4. **Welcome Screen (`WelcomeScreen`)**:
   - Quick start templates (Cyberpunk Scene, Character Sheet, Image Inpainting Workflow, Video Storyboard), recent project list, and one-click project creation.

---

## 7. Migration Execution Phases & Roadmap

```mermaid
gantt
    title Native 1:1 Implementation Roadmap
    dateFormat  YYYY-MM-DD
    section Phase A: Full UI Chrome & Header
    3-Row Frameless AppHeader & Window Controls       :a1, 2026-10-02, 3d
    Multi-Project TabsBar & Persistence Engine       :a2, after a1, 2d
    Live Task Queue & Batch API Status Line           :a3, after a2, 2d
    section Phase B: In-Node Rich Interactive UI
    Node UI Surface Widget System (Canvas Embedding) :b1, after a3, 4d
    Image Editor & Flagship Inpaint Mask Modal       :b2, after b1, 4d
    Full 24 Node Types Canvas Control Rendering       :b3, after b2, 5d
    section Phase C: Floating Overlays & Modals
    Settings, Image Viewer & History Modals          :c1, after b3, 3d
    Left Tools, Dock & View Controls Overlay Polish  :c2, after c1, 3d
    section Phase D: Graph Pipeline & Final Polish
    Live Graph Execution, Auto-Save & Serialization  :d1, after c2, 3d
    Full Performance & Memory Optimization (D3D11)   :d2, after d1, 2d
```

### Phase A: Full UI Chrome & Header Architecture ✅
1. [x] Recreate the complete 3-row `AppHeader` with frameless Windows drag regions, custom minimize/maximize/close, PIN always-on-top, mode switcher (Realtime vs Batch -50%), and telemetry widgets.
2. [x] Implement `TabsBar` with multi-project canvas tabs, session saving, and tab management.
3. [x] Build the collapsible Row 2 `Status Line` with live animated task counters, active snippet display, and auto-save countdown pill.

### Phase B: In-Node Rich Interactive UI & Inpainting Modal ✅
1. [x] Implement the node surface widget rendering system so interactive Qt controls (text areas, dropdowns, slots, buttons) are rendered directly inside node bodies on the D3D11 canvas.
2. [x] Implement the complete `ImageEditorModal` for brush mask inpainting, outpainting padding, and live multimodal preview.
3. [x] Implement rich interactive controls for all 24 node types.

### Phase C: Floating Overlays, Catalogs & Modals ✅
1. [x] Implement full `SettingsDialog` with all 7 tabs, `ImageViewer` lightbox, `StatisticsModal` history gallery, and `WelcomeScreen`.
2. [x] Connect `LeftToolsPanel`, `BottomNodeDock`, `ViewControlsBar`, `QuickSearchOverlay`, and `BottomMediaDock` with complete keyboard navigation.

### Phase D: Pipeline Data Flow, Serialization & Optimization ✅
1. [x] Implement graph data propagation: flowing text, images, and character definitions through wires from source to output nodes.
2. [x] Full project save/load compatibility (`.json`, `.PMP`, `.PMC`) and background session auto-saving.
3. [x] Final GPU memory optimization, texture mipmapping, audio SFX feedback, and 120 FPS stress validation.

---

## 8. Verification & Acceptance Criteria ✅
1. [x] **Visual Fidelity**: Pixel-perfect layout, colors, typography, glowing borders, animated indicators, and responsive panel sizing identical to the Electron app.
2. [x] **Interactive Node Controls**: All inputs, sliders, drop zones, buttons, and tables fully interactive directly on the canvas.
3. [x] **AI Capabilities**: Seamless prompt processing, vision analysis, Imagen 3 image generation, and multimodal inpainting.
4. [x] **Performance**: Smooth 120+ FPS canvas movement with instant multi-node dragging and zero latency on high-DPI displays.

