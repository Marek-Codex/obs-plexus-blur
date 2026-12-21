<div align="center">

![visitors](https://count.getloli.com/@Marek-Codex-obs-plexus-blur?name=Marek-Codex-obs-plexus-blur&theme=booru-lewd&padding=7&offset=0&align=top&scale=1&pixelated=1&darkmode=auto)

# OBS Plexus Blur

**8 high-precision GPU blur algorithms, frosted glass / acrylic cards, highlight-bloom cinema bokeh, and unified masking — zero Qt6 bloat.**

[![Release](https://img.shields.io/github/v/release/Marek-Codex/obs-plexus-blur?color=3CA0FF&style=flat-square)](https://github.com/Marek-Codex/obs-plexus-blur/releases)
[![CI](https://img.shields.io/github/actions/workflow/status/Marek-Codex/obs-plexus-blur/ci.yml?branch=main&style=flat-square)](https://github.com/Marek-Codex/obs-plexus-blur/actions)
[![Platform](https://img.shields.io/badge/OBS%20Studio-33%2B%20(Windows%20x64)-17181C?style=flat-square&logo=obsstudio&logoColor=3CA0FF)](#quick-start)
[![License](https://img.shields.io/badge/license-MIT-A4A7AE?style=flat-square)](LICENSE)

</div>

---

## Why Plexus Blur?

**OBS Plexus Blur** is a clean, ground-up Rust + C++17 rebuild of Marek's original `plexus-blur` prototype (inspired by *Composite Blur*). It replaces fragile manual kernel math and bloated shaders with a zero-dependency pure-Rust kernel planner, 8 focused HLSL `.effect` shaders, lazy VRAM allocation, thread-safe snapshots, and a native `libobs` filter property panel with **zero Qt6 dependencies**.

## 8 GPU Blur Algorithms

| Algorithm | Best For | Supported Types / Modes |
|---|---|---|
| **Gaussian** | Crisp, artifact-free photographic blur | Area, Motion, Zoom, Spin, Tilt-Shift, Radial Focus |
| **Dual Kawase** | Ultra-fast heavy blurs at 1080p/4K | Smooth continuous mip chain + residual blend |
| **Box** | Classic flat softening | Area, Zoom, Tilt-Shift |
| **Tent** | Smooth triangular falloff | Area, Motion |
| **Bilateral** | Skin/background smoothing with edge preservation | Premultiplied-safe color + alpha edge distance |
| **Pixelate** | Privacy & retro stylization | Square, Hexagon, Circle, Triangle, Diamond, Voronoi (+ rotation & smoothing) |
| **Bokeh** | Cinematic out-of-focus specular bloom | Golden-angle Vogel disk (`16 / 32 / 64` taps) + highlight boost |
| **Temporal** | Motion trails & dreamy echo | Frame blending with automatic scene-change rejection |

## Highlights

- **Background Compositing:** Keep your foreground source sharp while blurring a background source behind it (*None*, *Composite Behind*, *Blur Background Only*).
- **Frosted Glass / Acrylic Mode:** Turn any masked card or webcam overlay into a frosted panel with tint, micro-grain, top-edge sheen, and crisp SDF border.
- **Unified Masking:** *None*, *Crop*, *Rectangle*, *Circle*, *Source*, and *Image* masks with feathering, channel selection, and invert.
- **7 Quick Presets:** Jump straight into **Clean Webcam**, **Frosted Glass**, **Cinema Bokeh**, **Privacy Pixelate**, **Speed Zoom**, **Tilt Shift**, or **Ghost Trail**.
- **6 Core Reliability Fixes:** Input target clear + `GS_BLEND_ONE/ZERO`, `std::mutex` config snapshot with graphics-thread mask loading, `thread_local` cycle-recursion guard, lazy `gs_texrender_t` allocation, `video_get_color_space` HDR pass-through, and zero duplicate shader passes.

## Quick Start

1. Download **`obs-plexus-blur-1.0.0-windows-x64-installer.exe`** from [Releases](https://github.com/Marek-Codex/obs-plexus-blur/releases), close OBS Studio, and run it *(or extract the portable `.zip` into `C:\ProgramData\obs-studio\plugins\`)*.
2. Right-click any video source or scene in OBS Studio → **Filters** → **Effect Filters** → **`+`** → **`Plexus Blur`**.
3. Pick a **Quick Preset** or choose an algorithm, adjust strength/masking/glass options, and you're live.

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
├── crates/blur-core         # Zero-dep pure-Rust kernels (Gaussian, Vogel Bokeh, Dual Kawase) & presets
├── crates/obs-blur-ffi      # Minimal C ABI staticlib bridge
├── include/blur_ffi.h       # Shared C header
├── data/shaders/            # 8 clean HLSL .effect shaders (zero duplicate passes)
├── data/locale/en-US.ini    # Complete UI localization
├── src/                     # Thread-safe, lazy-allocated C++17 libobs filter (zero Qt6)
└── installer/               # Inno Setup 6 + PE export/import audit packaging
```

## Star History

[![Star History Chart](https://api.star-history.com/svg?repos=Marek-Codex/obs-plexus-blur&type=Date)](https://star-history.com/#Marek-Codex/obs-plexus-blur&Date)

---

<div align="center"><sub>Built by <b>Marek (Plexus Forge)</b> · MIT License</sub></div>
