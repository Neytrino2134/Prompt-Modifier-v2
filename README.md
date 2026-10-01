# Prompt Modifier - Native GPU Infinite Canvas

High-performance native Windows desktop application with a GPU-accelerated infinite reference canvas, built with **C++20**, **Qt 6**, and **Direct3D 11**. Designed as a scalable foundation for the next-generation visual node workspace for Prompt Modifier.

---

## 🚀 Key Features

- **Direct3D 11 GPU Canvas Renderer**:
  - Full GPU hardware rendering using custom HLSL vertex and pixel shaders.
  - Procedural infinite background grid with smooth multi-level zoom transitions.
  - Retained rendering with low CPU overhead and dynamic vertex batching.
  - Viewport/frustum culling with 2D bounding boxes.
- **Infinite Coordinate Space & Camera**:
  - Pan freely with Middle Mouse Button drag or Alt + Left Click.
  - Smooth exponential zoom anchored at the mouse cursor from 0.5% to 5000% (`0.005x` to `50x`).
  - Framing view (`F` or `Space`) to automatically frame selection or entire scene.
- **Image Import & Clipboard**:
  - Drag-and-drop multiple image files (PNG, JPG, WEBP, BMP, GIF, TIFF) directly from Windows Explorer onto the canvas with automatic grid/staggered layout centered at drop point.
  - Paste images directly from Windows clipboard (`Ctrl + V`) including screenshots, Snipping Tool captures, browser images, and copied file paths.
- **Asynchronous Image Decoding & Thumbnail Caching**:
  - Image loading and decoding execute on background worker threads (`QThreadPool`), keeping the UI at 60+ FPS without stuttering.
  - Disk thumbnail caching with SHA-256 hash invalidation for fast restarts.
- **Selection & Interaction**:
  - Click to select, `Ctrl + Click` to toggle multi-selection.
  - Marquee box drag selection on empty canvas.
  - Move multiple selected entities together in world coordinates.
  - Delete selected entities (`Delete` / `Backspace`).
- **Undo / Redo (Command Pattern)**:
  - Full Undo (`Ctrl + Z`) and Redo (`Ctrl + Y` / `Ctrl + Shift + Z`) support for adding, moving, and deleting entities.
  - Drag moves create a single consolidated command on mouse release.
- **Project Serialization**:
  - Save and load scene projects (`.pmproj` / `.json`) preserving camera coordinates, entities, dimensions, transforms, and metadata without storing runtime GPU handles.
- **Benchmark Mode & Performance HUD**:
  - Toggle live Performance Overlay with `F3`: displays Framerate (FPS), Frame Time (ms), Total Entities, Visible Entities, Draw Calls, Loaded Textures, and estimated VRAM usage.
  - Benchmark generator in menu / `Ctrl + B`: instantly spawns 100, 500, 1000, or 5000 procedural reference images in a grid to validate 60+ FPS GPU canvas performance.

---

## 🎮 Controls & Shortcuts

| Action | Control |
|---|---|
| **Pan Canvas** | `Middle Mouse Button Drag` or `Alt + Left Drag` |
| **Zoom at Cursor** | `Mouse Wheel` |
| **Select Image** | `Left Click` |
| **Multi-Select** | `Ctrl + Left Click` or `Marquee Drag` |
| **Move Selection** | `Left Drag` on selected image |
| **Delete Selection** | `Delete` or `Backspace` |
| **Paste Image / Files** | `Ctrl + V` |
| **Select All** | `Ctrl + A` |
| **Undo / Redo** | `Ctrl + Z` / `Ctrl + Y` (or `Ctrl + Shift + Z`) |
| **Frame Selection / All** | `F` or `Spacebar` |
| **Reset Zoom (100%)** | `Ctrl + 0` |
| **Toggle Performance HUD** | `F3` |
| **Run Benchmark (500 entities)** | `Ctrl + B` |

---

## 🛠️ Building & Running

### Prerequisites
- Windows 10/11 (x64)
- Visual Studio 2022 / 2026 with C++ Desktop Development (MSVC C++20)
- CMake 3.20+
- Qt 6.8+ (MSVC 64-bit)

### Quick Run
Double-click `run.bat` or run:
```cmd
build\Release\PromptModifier.exe
```

### Rebuilding from Source
Double-click `build.bat` or run:
```cmd
cmake -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH="D:/Qt/6.8.2/msvc2022_64"
cmake --build build --config Release
```
