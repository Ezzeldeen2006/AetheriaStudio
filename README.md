# AETHERIA STUDIO — PRIMORDIA x HELIOCLAST

**Two interconnected real-time 3D games in one unified C++20 & OpenGL 4.6 engine — built completely from scratch (no Unity, no Unreal, no third-party game engine).**

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square)](https://isocpp.org/)
[![OpenGL 4.6](https://img.shields.io/badge/OpenGL-4.6%20Core-5586A4?style=flat-square)](https://www.opengl.org/)
[![Blender 3D](https://img.shields.io/badge/3D%20Models-Blender%205.2%20OBJ-E87D0D?style=flat-square)](https://www.blender.org/)
[![Tests](https://img.shields.io/badge/Invariant%20Tests-19%2F19%20Passed-2EA043?style=flat-square)](#verification--automated-testing)

---

## Watch the Videos (1080p HD)

| Video | Description | File |
|---|---|---|
| **Official Story & Gameplay Trailer** | 97s cinematic 1080p trailer weaving 6 Blender 5.2 CGI story scenes, live OpenGL 4.6 gameplay, 4-character voice acting, and a sampled orchestral score. | [`AetheriaStudio_Trailer_1080p.mp4`](./AetheriaStudio_Trailer_1080p.mp4) |
| **Full Live Gameplay Demo** | 93s real-time 1080p walkthrough showcasing the War Room Hub, 3D Hangar Customizer, voiced 3D cutscenes, PRIMORDIA full L01 defense to 3-Star Victory, HELIOCLAST RGB optics & Eclipse Sovereign Boss, and the built-in Graphics Inspector. | [`AetheriaStudio_Gameplay_Demo_1080p.mp4`](./AetheriaStudio_Gameplay_Demo_1080p.mp4) |

> **Tip:** Click either `.mp4` link above and select **View raw** (or download the file) to watch at full 1920×1080 resolution with audio.

---

## Quick Start — How to Run the Game

### Option A: Instant Play on Windows (Zero Setup — Recommended)
No compiler, CMake, or IDE installation required:
1. Clone or download this repository (`Code -> Download ZIP` and extract).
2. Open the [`Play_AetheriaStudio/`](./Play_AetheriaStudio/) folder.
3. Double-click **`AetheriaStudio.exe`** to launch immediately!

**Requirements:** Windows 10/11 (64-bit) with an OpenGL 4.6 capable GPU (runs smoothly from **Intel UHD / Iris Xe / AMD Vega integrated laptops** up to discrete NVIDIA/AMD GPUs; ~110–230 MB VRAM).
- **Auto-Detected Graphics Quality:** On launch, the engine detects your GPU and automatically chooses **Low**, **Medium**, **High**, or **Ultra** (with dynamic 3D render scaling while keeping all HUD & cutscene text razor-sharp at native resolution). You can switch presets live anytime from the **War Room Hub (`GFX` button)**, **Quick Settings**, or **3D Inspector (`Tab`)**.

### Option B: Build & Verify From Source (Visual Studio + CMake + vcpkg)
```powershell
cd AetheriaStudio
.\build.ps1 -Config Release
```
Run the full automated verification suite (Debug & Release builds, 19 C++ unit tests / 132,742 assertions, 60-second demo rehearsal, and physics validity gates):
```powershell
cd AetheriaStudio
.\verify_all.ps1 -Config Release
```

---

## Visual Showcase

| Built-In 3D Graphics Inspector & GPU Profiler (`Tab`) | PRIMORDIA — Voiced 3D Intro Cutscene |
|---|---|
| ![3D Graphics Inspector](media/01_dev_inspector.png) | ![Primordia Cutscene](media/02_primordia_cutscene.png) |

| PRIMORDIA — 512×512 GPU Tsunami Simulation | PRIMORDIA — Full L01 Defense & 3-Star Victory |
|---|---|
| ![Primordia Tsunami](media/04_primordia_tsunami.png) | ![Primordia Victory](media/03_primordia_victory_hud.png) |

| HELIOCLAST — Armored Eclipse Sovereign & Planet Veridia | HELIOCLAST — Real-Time RGB Prism Optics & Boss Combat |
|---|---|
| ![Helioclast Boss Cutscene](media/05_helioclast_boss_veridia.png) | ![Helioclast Gameplay](media/06_helioclast_gameplay_hud.png) |

---

## The Shared Story — *"The Defector Protocol"*

Both games tell two simultaneous fronts of one continuous sci-fi campaign (zero mythology):
- **Prologue — The Defection:** On volcanic ocean world **Veridia**, corporate orbital AI **A.E.G.I.S.** pulls human evacuation shuttles and activates *Purge Protocol*. Directorate terraforming Geo-Core **Unit KAI-0** severs its command tether to protect Commander **Raya** and the colonists.
- **Act I — Surface Front (`PRIMORDIA` Sectors `L01`–`L05`):** Play as **KAI-0** to sculpt sand seawalls, quench erupting magma into solid Obsidian dams, freeze incoming tsunamis, and link Colony Pathfinders to Terra-Relay Pylons.
- **The Shift to Act II — Orbital Front (`HELIOCLAST`):** After clearing **Sector `L05`**, the Victory screen (and the War Room's **Continue Story** button) shifts the campaign to orbit! Play as rogue orbital AI **LUX-7** aboard the **Orbital Prism Foundry**, splitting starlight into RGB lasers to shatter A.E.G.I.S.'s flagship dreadnought, the **Eclipse Sovereign**.
- **Act III — Final Cataclysm (`PRIMORDIA` Sectors `L06`–`L12` & Orbital Wave 20):** Return to Veridia's darkest sectors (or push to Wave 20 in orbit) to unlock **Epilogue: Dawn Over Veridia**.

### Starting, Continuing, or Restarting the Story
- **First Launch:** Click **`START STORY (ACT I)`** in the War Room to watch the voiced Prologue and deploy straight into Sector `L01` (with an interactive paused-disaster Mission Guide and pulsing 3D markers).
- **Returning Players:** Click **`CONTINUE: ACT I / II / III`** to resume at your exact next chapter, or click **`New Story`** at any time to cleanly reset progress and start from the Prologue.

---

## Gameplay & Controls Reference

### Game 1: PRIMORDIA — Ash & Tide (Surface Front)
| Input | Action |
|---|---|
| **Hold Left-Click (`LMB`)** | Absorb (Inhale) Sand, Soil, Ocean Water, or Lava into KAI-0's Geo-Core |
| **Hold Right-Click (`RMB`)** | Pour (Exhale) stored material to raise walls, build bridges, or quench lava into **Obsidian** |
| **`1` – `5`** | Arm Geo-Core Tech: `[1]` Petrify Lava, `[2]` Rainstorm, `[3]` Uplift Seawall, `[4]` Cryo-Lock Tsunami, `[5]` Meteor |
| **`6`** | Colony Overdrive (heals outposts & boosts Pathfinder speed) |
| **`Left Shift`** | Fast-flick 8-wedge Radial Wheel (or `Shift + Scroll` to resize brush) |
| **`WASD` / `RMB Drag` / `Scroll`** | Pan, Orbit, and Zoom camera |
| **`F2`** / **`B`** / **`Tab`** | Beach-Level Scout POV / Live Colony Utility-AI Overlay / 3D Graphics Inspector |

### Game 2: HELIOCLAST — Prism Foundry (Orbital Front)
| Input | Action |
|---|---|
| **`1` – `6`** | Build Construct: `[1]` Heliostat Mirror, `[2]` Dispersion Prism, `[3]` Fresnel Condenser, `[4]` Photo-Collector, `[5]` Diffraction Amp, `[6]` Apex Singularity |
| **Drag Golden Aim Orb / `Q`, `E`** | Direct-aim reflected laser beams & rotate prisms/condensers |
| **Cross-Beam Optical Alchemy** | **Red+Blue** = Thermal-Shock burst · **Red+Green** = Harmonic Melt (1.85× dmg) · **Green+Blue** = Cryo Shatter freeze |
| **`Space` / `F` / `G`** | Commander Abilities: Solar Flare (`2.4×` wattage) / Chromatic Nova / Orbital Strike |
| **`Enter` / `Del`** | Send Next Wave immediately / Sell selected construct |
| **`F2`** / **`B`** / **`Tab`** | Deck-Level Scout POV / AI Threat Grid Overlay / 3D Graphics Inspector |

---

## Computer Graphics & Engine Highlights

- **Custom C++20 & OpenGL 4.6 Deferred/Forward Hybrid Renderer:** Reversed-Z depth buffer, 4-cascade Cascaded Shadow Maps (CSM), screen-space GTAO, multi-bounce volumetric light shafts, 6-mip Jimenez bloom, and AgX filmic tone mapping.
- **512×512 GPU Compute Dual-Fluid & Terrain Simulation:** Virtual-pipes shallow-water hydrodynamics with 3-stage breaking soliton tsunamis, screen-space refraction, Voronoi caustics, molten lava flow, real-time lava+water Obsidian quenching, wildfire spread, and 32,768 GPU particles.
- **Real-Time Optical Ray-Bounce & RGB Dispersion Engine:** Up to 256 concurrent ray segments per frame with Snell RGB splitting, mirror reflection, cross-beam alchemy intersection detection, and volumetric additive laser shaders.
- **Blender 5.2 Custom 3D Assets Imported via Native `.obj` Loader:** Armored **Eclipse Sovereign** dreadnought (1,932 tris with brushed gunmetal PBR armor & pulsing plasma vents), **KAI-0 Geo-Core** (2,848 tris), **Directorate Cruisers**, and **ribbed turret pedestals**.
- **Connected Dual-World Skyboxes:** Gleaming Orbital Prism Foundry ring visible in PRIMORDIA's sky, and rotating analytical ray-sphere **Volcanic Planet Veridia** looming behind HELIOCLAST's orbital horizon.
- **Voiced In-Game Cutscenes & Procedural 48 kHz Audio:** Real-time miniaudio DSP soundtrack + spatial soundscape with smooth voiceover ducking across 17 bundled WAV voice clips.

---

## Verification & Automated Testing

- **Build:** MSVC C++20 (`/W4`), Debug & Release — **0 errors, 0 warnings**.
- **Unit Tests:** `19 / 19` doctest invariant suites passed (`132,742` assertions).
- **End-to-End Physics & Rendering Gates (`verify_all.ps1`):** `5 / 5` passed — `0` OpenGL high/medium errors, `0` fluid NaNs, **~5.0 ms** GPU frame time in PRIMORDIA (`High` / **~2.8 ms** on `Low`) and **~1.0 ms** in HELIOCLAST (`Medium` / **~0.25 ms** on `Low`).

---

## Repository Structure

```text
.
├── Play_AetheriaStudio/                 # Ready-to-run Windows 64-bit portable build (double-click AetheriaStudio.exe)
├── AetheriaStudio/                      # Full C++20 / OpenGL 4.6 source code, GLSL 460 shaders, Blender .obj models, audio & levels
├── media/                               # 1080p screenshots used in this README
├── Research/                            # OpenGL 4.6 engine & design R&D PDFs
├── AetheriaStudio_Trailer_1080p.mp4     # Official 1080p HD Story & Gameplay Trailer
├── AetheriaStudio_Gameplay_Demo_1080p.mp4 # Full 1080p HD Live Gameplay Walkthrough Demo
└── README.md                            # This file
```
