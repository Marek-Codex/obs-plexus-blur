<div align="center">

![visitors](https://count.getloli.com/@Marek-Codex-obs-plexus-blur?name=Marek-Codex-obs-plexus-blur&theme=booru-lewd&padding=7&offset=0&align=top&scale=1&pixelated=1&darkmode=auto)

# OBS Plexus Blur

**8 high-precision GPU blur algorithms, Orton/Dreamy glow blend modes, frosted glass with prism fringe, half/quarter-res scaling, HDR `GS_RGBA16F`, and clean Basic + Expandable Advanced controls — zero Qt6 bloat.**

[![Release](https://img.shields.io/github/v/release/Marek-Codex/obs-plexus-blur?color=3CA0FF&style=flat-square)](https://github.com/Marek-Codex/obs-plexus-blur/releases)
[![CI](https://img.shields.io/github/actions/workflow/status/Marek-Codex/obs-plexus-blur/ci.yml?branch=main&style=flat-square)](https://github.com/Marek-Codex/obs-plexus-blur/actions)
[![Platform](https://img.shields.io/badge/OBS%20Studio-33%2B%20(Windows%20x64)-17181C?style=flat-square&logo=obsstudio&logoColor=3CA0FF)](#quick-start)
[![License](https://img.shields.io/badge/license-MIT-A4A7AE?style=flat-square)](LICENSE)

</div>

---

## Why Plexus Blur?

**OBS Plexus Blur** is a clean, ground-up Rust + C++17 rebuild of Marek's original `plexus-blur` prototype (inspired by *Composite Blur*). It combines a zero-dependency pure-Rust kernel planner, 8 focused HLSL `.effect` shaders, cached GPU parameters, automatic VRAM target reclamation, HDR 16-bit float precision, and a native `libobs` filter UI that stays minimal by default and expands when you want fine-grained control — with **zero Qt6 dependencies**.

## 8 GPU Blur Algorithms

| Algorithm | Best For | Supported Types / Modes |
|---|---|---|
| **Gaussian** | Crisp, artifact-free photographic blur | Area, Directional, Motion, Zoom, Spin, Tilt-Shift, Radial Focus, Cross |
| **Dual Kawase** | Ultra-fast heavy blurs at 1080p/4K | Smooth continuous mip chain + residual blend |
| **Box** | Classic flat softening | Area, Directional, Zoom, Tilt-Shift |
| **Tent** | Smooth triangular falloff | Area, Directional, Motion |
| **Bilateral** | Skin/background smoothing with edge preservation | Area, Directional (premultiplied-safe color + alpha edge distance) |
| **Pixelate** | Privacy & retro stylization | Square, Hexagon, Circle, Triangle, Diamond, Voronoi (+ rotation & smoothing) |
| **Bokeh** | Cinematic out-of-focus specular bloom | Golden-angle Vogel disk (`16 / 32 / 64` taps) + highlight boost |
| **Temporal** | Motion trails & dreamy echo | Frame blending with automatic scene-change rejection |

## Highlights (v1.1.1)

- **Clean Basic + Expandable Advanced UI:** Always-visible essentials (*Quick Preset*, *Algorithm*, *Blur Type*, *Amount / Radius*, *Opacity / Mix*), plus **`Show Advanced Blur Settings`** and collapsible checkable groups for **Background Compositing**, **Frosted Glass / Acrylic**, and **Effect Mask**.
- **Blend Modes & Opacity Mix:** Fade blur seamlessly (`0–100%`) or stack **Dreamy Glow (Screen)**, **Orton Glow (Soft-Light Bloom)**, and **Lighten**.
- **Half / Quarter-Res Processing:** Drop internal resolution to `50%` or `25%` for **4×–16× faster** heavy Bokeh, Bilateral, and Gaussian blurs.
- **True HDR (`GS_RGBA16F`) & Edge Handling:** Automatically uses 16-bit float targets on HDR/scRGB sources to avoid clipping & banding, plus selectable **Clamp** vs **Transparent Border** edge handling.
- **Frosted Glass / Acrylic + Prism Fringe:** Turn any masked card or webcam overlay into a frosted panel with tint, micro-grain, radial RGB **Prism Fringe**, top-edge sheen, and crisp SDF border — even when blur radius is `0`.
- **Visual Mask & Focus Overlay:** Toggleable `#3CA0FF` Plexus cyan guide overlay for lining up Crop, Rounded Rectangle, Circle, Source/Image masks, Tilt-Shift bands, and Radial Focus rings.
- **Zero-Waste Engine:** Cached Rust kernels (zero steady-state per-frame FFI math), direct final composite draw (no extra full-res RT/blit pass), automatic VRAM target reclamation on mode switch, `std::mutex` config snapshots, and `thread_local` recursion guards.

## 9 Quick Presets

| Preset | Engine | Highlight |
|---|---|---|
| **Clean Webcam Depth** | Dual Kawase | Fast, natural background separation |
| **Frosted Glass Card** | Dual Kawase + Glass | Rounded acrylic card with subtle tint, sheen & prism fringe |
| **Cinema Bokeh (Hex + Bloom)** | Bokeh (Half-Res) | 6-blade specular bloom tuned for smooth 60 fps |
| **Privacy Pixelate** | Pixelate | Rounded-rect privacy mask for chat/desktop sensitive areas |
| **Anime Speed Zoom** | Gaussian Zoom | Radial speed lines from frame center |
| **Tilt-Shift Miniature** | Gaussian Tilt-Shift | Crisp center focus band with feathered top/bottom falloff |
| **Ghost Motion Trail** | Temporal | Echo trail with automatic scene-cut rejection |
| **Dreamy Orton Glow** | Dual Kawase (Half-Res) | 48% Soft-Light + Screen photographic bloom |
| **Prism Frosted Card** | Dual Kawase + Glass | Deep smoky acrylic card with pronounced radial RGB fringe |

## Quick Start

1. Download **`obs-plexus-blur-1.1.1-windows-x64-installer.exe`** from [Releases](https://github.com/Marek-Codex/obs-plexus-blur/releases), close OBS Studio, and run it.
   - Or use the portable `.zip`: extract `obs-plexus-blur` (`obs-plexus-blur.dll` + `data\`) into `C:\ProgramData\obs-studio\plugins\` for standard Windows OBS, or into `<OBS root>\plugins\` for **Portable OBS (`portable_mode` / `--portable`)** *(which ignores `ProgramData`)*. If upgrading via ZIP from an older release, delete any legacy `obs-plexus-blur\bin\64bit\` folder after extracting.
2. Right-click any video source or scene in OBS Studio → **Filters** → **Effect Filters** → **`+`** → **`Plexus Blur`**.
3. Pick a **Quick Preset** or tweak the basic controls — check **`Show Advanced Blur Settings`** or any collapsible group whenever you want deeper control.

## Building from Source

```powershell
# Seed .deps\obs (headers + obs.lib; no Qt6 required)
.\scripts\bootstrap-deps.ps1

# Run Rust tests + release build + CMake Ninja MSVC + PE audit + Inno Setup package
.\installer\package.ps1

# Install locally (close OBS first)
.\install.ps1
```

## Architecture

```text
obs-plexus-blur
├── crates/blur-core         # Zero-dep pure-Rust kernels (Gaussian, Vogel Bokeh, Dual Kawase) & 9 presets
├── crates/obs-blur-ffi      # Minimal C ABI staticlib bridge
├── include/blur_ffi.h       # Shared C header
├── data/shaders/            # 8 clean HLSL .effect shaders (edge modes, blend modes, prism fringe, overlay)
├── data/locale/en-US.ini    # Complete UI localization
├── src/                     # Thread-safe, HDR-ready, kernel-cached C++17 libobs filter (zero Qt6)
└── installer/               # Inno Setup 6 + PE export/import audit packaging
```

## Star History

[![Star History Chart](https://api.star-history.com/svg?repos=Marek-Codex/obs-plexus-blur&type=Date)](https://star-history.com/#Marek-Codex/obs-plexus-blur&Date)

---

<div align="center"><sub>Built by <b>Marek (Plexus Forge)</b> · MIT License</sub></div>
