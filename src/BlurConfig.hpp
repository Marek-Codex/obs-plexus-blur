#pragma once

#include <cstdint>
#include <string>

namespace plexus::blur {

enum class Algorithm : int {
    Gaussian = 0,
    DualKawase = 1,
    Box = 2,
    Pixelate = 3,
    Temporal = 4,
    Tent = 5,
    Bilateral = 6,
    Bokeh = 7,
};

enum class BlurType : int {
    Area = 0,
    Directional = 1,
    Motion = 2,
    Zoom = 3,
    Spin = 4,
    TiltShift = 5,
    RadialFocus = 6,
    Cross = 7,
};

enum class PixelShape : int {
    Square = 0,
    Hexagon = 1,
    Circle = 2,
    Triangle = 3,
    Diamond = 4,
    Voronoi = 5,
};

enum class BackgroundMode : int {
    None = 0,
    CompositeBehind = 1,
    BlurBgOnly = 2,
};

enum class MaskType : int {
    None = 0,
    Crop = 1,
    Rectangle = 2,
    Circle = 3,
    Source = 4,
    Image = 5,
};

enum class MaskChannel : int {
    Alpha = 0,
    Luminance = 1,
};

enum class BlendMode : int {
    Normal = 0,
    DreamyGlow = 1,
    OrtonGlow = 2,
    Lighten = 3,
};

enum class ProcessingScale : int {
    Full = 0,
    Half = 1,
    Quarter = 2,
};

enum class EdgeMode : int {
    Clamp = 0,
    Transparent = 1,
};

struct MaskSettings {
    bool enabled = false;
    MaskType type = MaskType::Rectangle;
    MaskChannel channel = MaskChannel::Alpha;
    bool invert = false;
    float cropLeft = 0.0f;
    float cropRight = 0.0f;
    float cropTop = 0.0f;
    float cropBottom = 0.0f;
    float centerX = 50.0f;
    float centerY = 50.0f;
    float width = 40.0f;
    float height = 40.0f;
    float cornerRadius = 0.0f;
    float feather = 2.0f;
    std::string sourceName;
    std::string imagePath;

    bool isActive() const { return enabled && type != MaskType::None; }
    bool needsMaskTexture() const
    {
        return isActive() && (type == MaskType::Source || type == MaskType::Image);
    }
};

struct GlassSettings {
    bool enabled = false;
    uint32_t tintColorObs = 0xFF0E0C0B; // OBS color is ABGR
    float tintOpacity = 35.0f;
    float grain = 20.0f;
    float prism = 0.0f;
    float borderWidth = 1.5f;
    float borderOpacity = 18.0f;
    float sheen = 22.0f;
};

struct FilterSnapshot {
    Algorithm algorithm = Algorithm::DualKawase;
    BlurType type = BlurType::Area;
    float radius = 12.0f;
    float mix = 1.0f; // 0..1 global opacity / mix
    BlendMode blendMode = BlendMode::Normal;
    ProcessingScale processingScale = ProcessingScale::Full;
    EdgeMode edgeMode = EdgeMode::Clamp;
    bool previewOverlay = false;

    float angle = 0.0f;
    int quality = 1;
    int passes = 1;
    PixelShape pixelShape = PixelShape::Square;
    float pixelSmoothing = 8.0f;
    float pixelRotation = 0.0f;
    float temporalThreshold = 1.0f;
    float bilateralTolerance = 0.15f;
    int apertureBlades = 0;
    float apertureRotation = 0.0f;
    float bokehThreshold = 0.65f;
    float bokehBoost = 3.5f;
    float centerX = 0.5f;
    float centerY = 0.5f;
    float focusWidth = 0.2f;
    float focusFeather = 0.3f;

    bool bgEnabled = false;
    BackgroundMode bgMode = BackgroundMode::None;
    std::string bgSourceName;

    GlassSettings glass;
    MaskSettings mask;

    bool bgActive() const
    {
        return bgEnabled && bgMode != BackgroundMode::None && !bgSourceName.empty();
    }
};

} // namespace plexus::blur
