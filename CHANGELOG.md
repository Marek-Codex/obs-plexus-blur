# Changelog

All notable changes to **OBS Plexus Blur** are documented in this file.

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
