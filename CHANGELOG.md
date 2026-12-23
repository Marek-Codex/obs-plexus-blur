# Changelog

All notable changes to **OBS Plexus Blur** are documented in this file.

## [1.1.1] — 2026-12-23

### Changed & Fixed
- **OBS Studio 33+ flattened packaging:** Moved plugin output to `obs-plexus-blur\obs-plexus-blur.dll` + `data\` (no `bin\64bit\`).
- **Safe upgrade cleanup:** `install.ps1` and the Inno Setup installer detect and safely remove obsolete legacy `bin\64bit\` DLL files after successful installation (with OBS closed).
- **Portable OBS documentation:** Updated `README.md` ZIP instructions for both standard (`C:\ProgramData\obs-studio\plugins\`) and portable (`<OBS root>\plugins\`) OBS installs.
- **Startup log version:** Updated `obs_module_load` log banner to report `v1.1.1`.

## [1.1.0] — 2026-12-21

### Added
- **Basic + Expandable Advanced Native UI (zero Qt6):**
  - Clean default view with only **Quick Preset**, **Algorithm**, **Blur Type**, **Amount / Radius**, and **Opacity / Mix (%)** (plus the primary knob when relevant).
  - Expandable **`Show Advanced Blur Settings`** toggle revealing Blend Mode, Processing Resolution, Edge Handling, Quality, Passes, Pixel/Bokeh/Bilateral/Temporal tuning, Focus Center/Feather, and Preview Overlay.
  - Checkable collapsible groups (`OBS_GROUP_CHECKABLE`) for **Background Compositing**, **Frosted Glass / Acrylic**, and **Effect Mask** with full backward compatibility for v1.0.0 scenes.
- **Opacity / Mix (`0–100%`) & Blend Modes:** Global mix control plus *Normal*, *Dreamy Glow (Screen)*, *Orton Glow (Soft-Light Bloom)*, and *Lighten* (premultiplied-alpha safe).
- **Processing Resolution Scaling (`Full 100%` / `Half 50%` / `Quarter 25%`):** `4×–16×` GPU speedup for heavy Bokeh, Bilateral, Gaussian, Dual Kawase, Box, and Tent blurs.
- **Edge Handling (`Clamp` vs `Transparent Border`):** Eliminates edge smearing and dark borders on transparent overlays and masked cards.
- **Prism Fringe / Chromatic Shift (`0–100%`):** Radial RGB dispersion built into Frosted Glass / Acrylic mode.
- **Visual Mask & Focus Zone Preview Overlay:** Toggleable `#3CA0FF` Plexus cyan tint + 2 px analytic edge/focus guide lines for positioning Crop, Rectangle, Circle, Source/Image masks, Tilt-Shift bands, and Radial Focus rings.
- **2 New Quick Presets (9 total):** *Dreamy Orton Glow* and *Prism Frosted Card* (and *Cinema Bokeh* now defaults to Half-Res for effortless 60 fps).

### Changed & Optimized
- **Cached Rust Kernels on Graphics Thread:** `GaussianKernel`, `BokehTapSet`, and `KawasePlan` are now cached by input key for zero steady-state per-frame CPU/FFI math.
- **Direct Composite Draw (Zero Extra RT & Blit):** Removed the intermediate `composite` render target — `composite.effect` draws straight to OBS's output, saving a full-resolution GPU pass every frame.
- **Automatic VRAM Target Reclamation:** Inactive render targets (`levels[0..8]`, `history`, `bgRender`, `merged`, `maskRender`, `downscale`) are freed immediately on mode switch instead of staying resident until destroy.
- **True HDR / 10-bit Precision (`GS_RGBA16F`):** Automatically upgrades internal targets to `GS_RGBA16F` for `GS_CS_709_EXTENDED` / `GS_CS_709_SCRGB` sources to prevent highlight clipping and gradient banding.
- **Frosted Glass & Background at `Radius = 0`:** Glass tint/border/sheen/prism and Background compositing remain active even when blur radius is animated down to `0`.
- **Preset Hygiene:** Selecting a preset updates algorithm slider limits *before* writing radius and resets neutral overrides (`angle`, `center`, `mask_invert`, `preview_overlay`, `bg_enabled`) so previous tweaks never bleed over.

## [1.0.0] — 2026-12-21

### Added
- **Clean Rebuild (Pure Rust + C++17 `libobs`, zero Qt6):**
  - `blur-core`: Zero-dependency pure-Rust kernel generator (`GaussianKernel` bilinear-paired up to 128 pairs, `BokehTapSet` golden-angle Vogel spiral disk for 16/32/64 taps, `KawasePlan` continuous mip divisors with residual mix ratio and tiny-frame safety).
  - `obs-blur-ffi`: Minimal C ABI static library bridge (`include/blur_ffi.h`).
- **8 GPU Blur Algorithms (8 clean HLSL `.effect` shaders):**
  - *Gaussian* (supports Area, Motion, Zoom, Spin, Tilt-Shift, Radial Focus)
  - *Dual Kawase* (smooth continuous mip chain)
  - *Box* (Area, Zoom, Tilt-Shift)
  - *Tent* (Area, Motion)
  - *Bilateral* (premultiplied-safe edge-preserving smoothing)
  - *Pixelate* (Square, Hexagon, Circle, Triangle, Diamond, Voronoi + rotation & smoothing)
  - *Bokeh* (highlight-bloom cinema aperture blur)
  - *Temporal* (frame-history ghosting with scene-change rejection)
- **Background Compositing & Frosted Glass / Acrylic Mode:**
  - *None*, *Composite Behind*, and *Blur Background Only* modes with safe blend-state isolation.
  - Configurable frosted glass tint, micro-grain, top-edge sheen, and crisp SDF border.
- **Unified Masking Pipeline:** *None*, *Crop*, *Rectangle*, *Circle*, *Source*, and *Image* masks with feathering, channel selection, and inversion.
- **7 Quick Presets:** *Clean Webcam*, *Frosted Glass*, *Cinema Bokeh*, *Privacy Pixelate*, *Speed Zoom*, *Tilt Shift*, and *Ghost Trail*.
- **6 Reliability & Correctness Fixes over Original Prototype:**
  1. Cleared input render targets with strict `GS_BLEND_ONE / GS_BLEND_ZERO` to stop ghost trails and alpha buildup.
  2. Snapshot-protected settings (`std::mutex`) with graphics-thread-only mask image texture updates.
  3. `thread_local` recursion guard + blend-state push/pop around `obs_source_video_render` to prevent cycles when referencing self/parent scenes.
  4. Lazy `gs_texrender_t` allocation so unused modes cost zero VRAM.
  5. Proper `video_get_color_space` pass-through for HDR / wide-gamut sources.
  6. Removed dead duplicate shader passes and unused Qt6 runtime dependencies.
- **Packaging:** Portable ZIP, Inno Setup 6 installer, `SHA256SUMS.txt`, PE export/import audit (`10/10` OBS exports, `0` forbidden DLLs including zero Qt6), and GitHub Actions CI.
