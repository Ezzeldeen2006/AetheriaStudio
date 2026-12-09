# AETHERIA STUDIO — Dual-Game OpenGL 4.6 Experience Hub

**AETHERIA STUDIO** is a unified C++20 / OpenGL 4.6 Core Profile graphics engine and interactive experience hub featuring two distinct 3D games built on a shared Direct State Access (DSA) rendering pipeline, procedural audio engine, and live Dev Studio inspector:

1. **HELIOCLAST: Prism Foundry** — Real-time optical physics tower defense & cross-beam alchemy.
2. **PRIMORDIA: Ash & Tide** — Elemental spirit god game with GPU compute dual-fluid (shallow-water + lava/obsidian) simulation and a living tribe.

---

## Quick Start

### Option 1: Play Immediately (No Build Required)
Open `..\Play_AetheriaStudio\` and double-click **`AetheriaStudio.exe`**.

### Option 2: Build from Source (Visual Studio 2026 + CMake + vcpkg)
Run the one-command build & unit test script from inside `AetheriaStudio\`:
```powershell
.\build.ps1 -Config Release -Test
```
This generates a single Visual Studio solution at `build-vs2026\AetheriaStudio.slnx` (with `AetheriaStudio` set as the startup project), builds `AetheriaStudio.exe`, and runs all 19 `doctest` unit tests (`AetheriaStudio_tests.exe`).

Alternatively, open the `AetheriaStudio\` folder directly in Visual Studio 2026 (**File → Open → Folder...**), which automatically loads `CMakePresets.json`.

---

## Games & Controls

### 1. HELIOCLAST: Prism Foundry
Defend the **Solar Heart** from waves of Anomalies and Eclipse Bosses by bending and splitting sunlight beams across the arena.
- **1–6**: Select construct to place (`Mirror`, `Prism`, `Condenser`, `Collector`, `Amplifier`, `Singularity`)
- **Left-Click**: Place construct / select construct / drag & aim mirrors live
- **Q / E** (or **Shift + Scroll**): Rotate selected construct or placement preview
- **Delete / Backspace**: Sell selected construct
- **Enter**: Start next wave
- **Space / F / G**: Commander abilities — `Solar Flare`, `Chromatic Nova`, `Orbital Solar Strike`
- **WASD / Scroll / Right-Drag**: Pan, zoom, and orbit camera
- **B**: Toggle AI Vision Threat Heatmap & dynamic A* enemy paths
- **Tab**: Toggle Live 3D ImGuizmo Dev Studio & GPU Profiler

### 2. PRIMORDIA: Ash & Tide
Wield the **Breath of the World** to protect your coastal villages from volcanic eruptions, wildfires, and tsunamis while sculpting land bridges so your Shamans can awaken every Ancient Totem.
- **Hold Left-Click (LMB)**: Scoop Sand, Water, Lava, or Soil into your Spirit Orb
- **Hold Right-Click (RMB)**: Pour carried element (or orbit camera when Orb is empty)
- **Z / X / C / V / G**: Filter pickup material (`Auto`, `Sand`, `Water`, `Lava`, `Soil`)
- **Left Shift**: Open 8-wedge Spirit Radial Wheel; **[ / ]**: Shrink / grow brush
- **1–6**: Elemental Totem Powers (`Petrify`, `Rainstorm`, `Uplift Wall`, `Jellify Water`, `Meteor`, `Tribal Zeal`)
- **WASD / Q / E / Scroll**: Pan, rotate, and zoom camera
- **Space / , / .**: Pause or change simulation speed (0.5x / 1x / 2x)
- **H**: Open in-game Codex (How-to-Play guide)
- **F9 / F10 / F11**: Instant visual showcase presets (`Lava & Godrays`, `Night Tsunami`, `Cataclysm & Wildfire`)
- **Tab**: Toggle Live G-Buffer, CSM, Fluid Compute Buffer Inspector & Shader Hot-Reload (`F5`)

---

## Core Graphics & Engine Features
- **OpenGL 4.6 Core DSA** with `KHR_debug`, Reversed-Z 32F depth, RGBA16F HDR, 6-mip Jimenez Bloom, and AgX tonemapping
- **GPU Compute Dual-Fluid Simulation** (shallow-water pipe model + thermal magma-to-obsidian solidification)
- **3-Cascade CSM Shadows**, **GTAO**, **Volumetric Sun Godrays**, and **Water SSR**
- **Analytical RGB Optical Ray-Bounce Solver** with Snell dispersion and raymarched plasma singularities
- **Real-Time 48 kHz Stereo Procedural Audio** (`miniaudio`)
- **Live Tab Dev Studio** with ImGuizmo 3D manipulation and triple-buffered `GL_TIMESTAMP` GPU pass profiler
