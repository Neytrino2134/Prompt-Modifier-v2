# PromptModifier2 v0.1.0: Native C++20 / Qt 6.8 / Direct3D 11 Edition

**PromptModifier2** is a 100% native, ultra-high-performance Windows desktop application replacing the previous Electron/React prototype (`prompt-modifier-0.2.9-electron-css-vite`).

Built with **C++20**, **Qt 6.8.2**, and **Direct3D 11**, it delivers a hardware-accelerated 120+ FPS infinite canvas with full AI node graph execution, inpainting brush editing, and live multi-project tabs.

---

## 🌟 Architecture & Key Subsystems

### 1. Direct3D 11 GPU Infinite Canvas
- **Hardware-Accelerated Viewport**: 120+ FPS rendering of thousands of nodes with instant pan and zoom (10% to 3000%).
- **Cubic Bézier Spline Connections**: Hardware tessellation with animated flow pulse dashes indicating active pipeline data transfer.
- **2.0x Supersampled Vector UI**: Crisp typography and controls at any zoom level with GPU texture caching.
- **R-Tree Spatial Index & Frustum Culler**: High-performance Retained Mode viewport culling.
- **Interactive Tools**:
  - `V` (Select & Move)
  - `C` (Laser Wire Cutter)
  - `S` (Marquee Box Selection)
  - `R` (Reroute Junctions)
  - `G` (Node Grouping & Alignment)
  - `Tab` / `Shift+A` (Quick Search & Spawn Overlay)

### 2. Complete 24-Node AI Creative Suite
- **AI Image Editor**: Dual-slot (Slot A / Slot B) generation, aspect ratio & resolution selector, inpainting modal trigger.
- **Text Input & Prompt Processor**: Syntax highlighting, token estimation, Gemini 2.0 prompt enhancement.
- **Character Studio**: Character Card, Consistent Multi-Angle Generator, Character Analyzer.
- **Vision & Analysis**: Deep Gemini Multimodal Vision analysis, color palette extraction, prompt reverse engineering.
- **Video & 3D**: Video prompt processor, timeline editor, Tripo3D mesh generation.
- **Script & Screenplay**: Screenplay scene writer, dialogue breakdown, shot list extractor.
- **Data & Safety**: PII filtering, API key protection, JSON/CSV dataset reader.

### 3. Integrated Modals & Tools
- **Inpainting Mask Editor Modal (`ImageEditorModal`)**: Interactive brush/eraser canvas with adjustable radius, hardness, and opacity + mask PNG export.
- **Full-Resolution Lightbox Viewer (`ImageViewerModal`)**: 100% to 1600% zoom, pan, pixel inspection, and clipboard copy.
- **Preset Catalog & Character Library (`CatalogModal`)**: Categorized prompt templates with 1-click canvas spawning.
- **Live Task Queue (`TaskQueueModal`)**: Real-time monitor of background AI generation jobs.
- **Live Graph Telemetry (`StatisticsModal`)**: Graph topology metrics, token estimates, Direct3D framerate & VRAM telemetry.
- **7-Tab Settings Dialog (`SettingsDialog`)**: API keys, appearance themes, autosave intervals, AI models, sound effects, and cloud backup.
- **Audio Service (`AudioService`)**: Native Windows sound notifications on task completion, wire connection, and node actions.
- **Bottom Media Dock (`BottomMediaDock`)**: Audio/video player with real-time waveform visualizer, scrubber, and loop playback.

---

## ⌨️ Controls & Shortcuts

| Shortcut | Action |
|---|---|
| `Middle Mouse Drag` / `Alt + Left Drag` | Pan infinite canvas |
| `Mouse Wheel` | Zoom centered at cursor |
| `Left Click` | Select node or image |
| `Ctrl + Left Click` | Toggle multi-selection |
| `Marquee Drag` | Box select multiple entities |
| `Tab` / `Shift + A` / `Space` | Quick Search & spawn node popup |
| `Delete` / `Backspace` | Delete selected nodes / connections |
| `Ctrl + C` / `Ctrl + V` | Copy / Paste nodes and images |
| `Ctrl + D` | Duplicate selection |
| `Ctrl + Z` / `Ctrl + Y` | Undo / Redo |
| `F` | Frame all / Frame selection |
| `F3` | Toggle Performance HUD Overlay |
| `F11` | Toggle Fullscreen Mode |
| `Ctrl + K` | Open Settings Dialog |
| `Ctrl + T` | Open Task Queue |
| `Ctrl + H` | Open Generation History |

---

## 🛠️ Building & Running

### Requirements
- Windows 10/11 x64
- Visual Studio 2022 / 2026 (MSVC C++20)
- Qt 6.8.2 MSVC 64-bit (`D:/Qt/6.8.2/msvc2022_64`)
- CMake 3.20+

### Build Instructions
```cmd
cmake -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH="D:/Qt/6.8.2/msvc2022_64"
cmake --build build --config Release
```

### Run Binary
```cmd
build\Release\PromptModifier2.exe
```
