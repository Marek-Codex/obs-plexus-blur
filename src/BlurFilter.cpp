#include "BlurFilter.hpp"
#include "BlurConfig.hpp"
#include "BlurMask.hpp"
#include "blur_ffi.h"

#include <graphics/image-file.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <util/platform.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <string>
#include <unordered_set>

namespace {

using namespace plexus::blur;

constexpr const char *kSourceId = "plexus_blur_filter";
constexpr const char *kPreset = "quick_preset";
constexpr const char *kAlgorithm = "algorithm";
constexpr const char *kType = "blur_type";
constexpr const char *kRadius = "radius";
constexpr const char *kMix = "mix";
constexpr const char *kShowAdvanced = "show_advanced";
constexpr const char *kBlendMode = "blend_mode";
constexpr const char *kProcessingScale = "processing_scale";
constexpr const char *kEdgeMode = "edge_mode";
constexpr const char *kPreviewOverlay = "preview_overlay";
constexpr const char *kAngle = "angle";
constexpr const char *kQuality = "quality";
constexpr const char *kPasses = "passes";
constexpr const char *kPixelShape = "pixel_shape";
constexpr const char *kPixelSmoothing = "pixel_smoothing";
constexpr const char *kPixelRotation = "pixel_rotation";
constexpr const char *kTemporalThreshold = "temporal_threshold";
constexpr const char *kBilateralTolerance = "bilateral_tolerance";
constexpr const char *kApertureBlades = "aperture_blades";
constexpr const char *kApertureRotation = "aperture_rotation";
constexpr const char *kBokehThreshold = "bokeh_threshold";
constexpr const char *kBokehBoost = "bokeh_boost";
constexpr const char *kCenterX = "center_x";
constexpr const char *kCenterY = "center_y";
constexpr const char *kFocusWidth = "focus_width";
constexpr const char *kFocusFeather = "focus_feather";
constexpr const char *kBgEnabled = "bg_enabled";
constexpr const char *kBgMode = "bg_mode";
constexpr const char *kBgSource = "bg_source";
constexpr const char *kGlassEnabled = "glass_enabled";
constexpr const char *kGlassTintColor = "glass_tint_color";
constexpr const char *kGlassTintOpacity = "glass_tint_opacity";
constexpr const char *kGlassGrain = "glass_grain";
constexpr const char *kGlassPrism = "glass_prism";
constexpr const char *kGlassBorderWidth = "glass_border_width";
constexpr const char *kGlassBorderOpacity = "glass_border_opacity";
constexpr const char *kGlassSheen = "glass_sheen";

// Thread-local cycle guard preventing stack overflows on recursive Scene/Source masks or backgrounds.
thread_local std::unordered_set<obs_source_t *> g_active_render_set;

bool supports_type(Algorithm algo, BlurType type)
{
    switch (algo) {
    case Algorithm::Gaussian:
        return true;
    case Algorithm::Box:
        return type == BlurType::Area || type == BlurType::Directional || type == BlurType::Zoom ||
               type == BlurType::TiltShift;
    case Algorithm::Tent:
        return type == BlurType::Area || type == BlurType::Directional || type == BlurType::Motion;
    case Algorithm::Bilateral:
        return type == BlurType::Area || type == BlurType::Directional;
    default:
        return type == BlurType::Area;
    }
}

bool algo_has_multiple_types(Algorithm algo)
{
    return algo == Algorithm::Gaussian || algo == Algorithm::Box || algo == Algorithm::Tent ||
           algo == Algorithm::Bilateral;
}

bool algo_supports_scaling(Algorithm algo)
{
    return algo != Algorithm::Pixelate && algo != Algorithm::Temporal;
}

uint32_t argb_to_obs_abgr(uint32_t argb)
{
    const uint32_t a = (argb >> 24) & 0xFF;
    const uint32_t r = (argb >> 16) & 0xFF;
    const uint32_t g = (argb >> 8) & 0xFF;
    const uint32_t b = argb & 0xFF;
    return (a << 24) | (b << 16) | (g << 8) | r;
}

int scale_divisor(ProcessingScale scale)
{
    switch (scale) {
    case ProcessingScale::Half:
        return 2;
    case ProcessingScale::Quarter:
        return 4;
    default:
        return 1;
    }
}

struct BlurFilter {
    obs_source_t *source = nullptr;

    // Thread-safe config snapshot (updated on UI thread, read on graphics thread).
    std::mutex configMutex;
    FilterSnapshot pending;
    bool maskImageDirty = false;
    std::string desiredMaskImagePath;

    // Graphics-thread-only dimensions, HDR format & history state.
    uint32_t width = 0;
    uint32_t height = 0;
    enum gs_color_format targetFormat = GS_RGBA;
    bool historyValid = false;
    Algorithm lastAlgorithm = Algorithm::DualKawase;

    // Graphics-thread-only cached Rust kernels (zero per-frame CPU/FFI recompute in steady state).
    BlurGaussianKernel cachedGaussian{};
    float cachedGaussianSigma = -1.0f;
    int cachedGaussianQuality = -1;
    bool gaussianCacheValid = false;

    BlurBokehTapSet cachedBokeh{};
    int cachedBokehQuality = -1;
    bool bokehCacheValid = false;

    BlurKawasePlan cachedKawase{};
    float cachedKawaseRadius = -1.0f;
    int cachedKawaseQuality = -1;
    uint32_t cachedKawaseW = 0;
    uint32_t cachedKawaseH = 0;
    bool kawaseCacheValid = false;

    // Shaders
    gs_effect_t *blurEffect = nullptr;
    gs_effect_t *boxEffect = nullptr;
    gs_effect_t *tentEffect = nullptr;
    gs_effect_t *bilateralEffect = nullptr;
    gs_effect_t *pixelateEffect = nullptr;
    gs_effect_t *temporalEffect = nullptr;
    gs_effect_t *compositeEffect = nullptr;
    gs_effect_t *copyEffect = nullptr;

    // Lazily allocated & automatically reclaimed render targets (zero `composite` RT — drawn direct!).
    gs_texrender_t *input = nullptr;
    gs_texrender_t *downscale = nullptr;
    gs_texrender_t *ping = nullptr;
    gs_texrender_t *pong = nullptr;
    gs_texrender_t *history = nullptr;
    gs_texrender_t *maskRender = nullptr;
    gs_texrender_t *bgRender = nullptr;
    gs_texrender_t *merged = nullptr;
    std::array<gs_texrender_t *, BLUR_MAX_KAWASE_LEVELS> levels{};

    // Graphics-thread-only mask image file.
    gs_image_file_ex_t maskImageFile = {};
    bool maskImageLoaded = false;
    std::string loadedMaskImagePath;

    // Cached shader parameters
    gs_eparam_t *blurImage = nullptr;
    gs_eparam_t *blurSecondImage = nullptr;
    gs_eparam_t *blurTexel = nullptr;
    gs_eparam_t *blurDirection = nullptr;
    gs_eparam_t *blurRadius = nullptr;
    gs_eparam_t *blurEdgeMode = nullptr;
    gs_eparam_t *blurCenterWeight = nullptr;
    gs_eparam_t *blurPairCount = nullptr;
    gs_eparam_t *blurOffsets = nullptr;
    gs_eparam_t *blurWeights = nullptr;
    gs_eparam_t *blurMixRatio = nullptr;
    gs_eparam_t *blurFrameSize = nullptr;
    gs_eparam_t *blurSampleCount = nullptr;
    gs_eparam_t *blurBokehOffsets = nullptr;
    gs_eparam_t *blurApertureBlades = nullptr;
    gs_eparam_t *blurApertureRotation = nullptr;
    gs_eparam_t *blurBokehThreshold = nullptr;
    gs_eparam_t *blurBokehBoost = nullptr;
    gs_eparam_t *blurCenter = nullptr;
    gs_eparam_t *blurFocusWidth = nullptr;
    gs_eparam_t *blurFocusFeather = nullptr;
    gs_eparam_t *blurFocusDirection = nullptr;

    gs_eparam_t *boxImage = nullptr;
    gs_eparam_t *boxTexel = nullptr;
    gs_eparam_t *boxDirection = nullptr;
    gs_eparam_t *boxRadius = nullptr;
    gs_eparam_t *boxEdgeMode = nullptr;
    gs_eparam_t *boxFrameSize = nullptr;
    gs_eparam_t *boxCenter = nullptr;
    gs_eparam_t *boxFocusWidth = nullptr;
    gs_eparam_t *boxFocusFeather = nullptr;
    gs_eparam_t *boxFocusDirection = nullptr;

    gs_eparam_t *tentImage = nullptr;
    gs_eparam_t *tentTexel = nullptr;
    gs_eparam_t *tentDirection = nullptr;
    gs_eparam_t *tentRadius = nullptr;
    gs_eparam_t *tentEdgeMode = nullptr;

    gs_eparam_t *bilateralImage = nullptr;
    gs_eparam_t *bilateralTexel = nullptr;
    gs_eparam_t *bilateralDirection = nullptr;
    gs_eparam_t *bilateralRadius = nullptr;
    gs_eparam_t *bilateralEdgeMode = nullptr;
    gs_eparam_t *bilateralSampleCount = nullptr;
    gs_eparam_t *bilateralEdgeTolerance = nullptr;

    gs_eparam_t *pixelateImage = nullptr;
    gs_eparam_t *pixelateRadius = nullptr;
    gs_eparam_t *pixelateFrameSize = nullptr;
    gs_eparam_t *pixelateShape = nullptr;
    gs_eparam_t *pixelateSmoothing = nullptr;
    gs_eparam_t *pixelateRotation = nullptr;

    gs_eparam_t *temporalCurrent = nullptr;
    gs_eparam_t *temporalHistory = nullptr;
    gs_eparam_t *temporalPersistence = nullptr;
    gs_eparam_t *temporalRejection = nullptr;

    gs_eparam_t *copyImage = nullptr;
    gs_eparam_t *copyBg = nullptr;

    CompositeParams compositeParams;
};

gs_texrender_t *ensure_target(gs_texrender_t *&slot, enum gs_color_format fmt)
{
    if (!slot)
        slot = gs_texrender_create(fmt, GS_ZS_NONE);
    return slot;
}

void destroy_target(gs_texrender_t *&slot)
{
    if (slot) {
        gs_texrender_destroy(slot);
        slot = nullptr;
    }
}

void destroy_all_targets(BlurFilter *f)
{
    destroy_target(f->input);
    destroy_target(f->downscale);
    destroy_target(f->ping);
    destroy_target(f->pong);
    destroy_target(f->history);
    destroy_target(f->maskRender);
    destroy_target(f->bgRender);
    destroy_target(f->merged);
    for (auto *&lvl : f->levels)
        destroy_target(lvl);
    f->historyValid = false;
}

void reclaim_unused_targets(BlurFilter *f, const FilterSnapshot &c, bool useScale)
{
    const bool needsAllLevels = (c.algorithm == Algorithm::DualKawase);
    const bool needsLevel0 = needsAllLevels || (c.algorithm == Algorithm::Gaussian && c.type == BlurType::Cross);
    if (!needsLevel0)
        destroy_target(f->levels[0]);
    if (!needsAllLevels) {
        for (size_t i = 1; i < f->levels.size(); ++i)
            destroy_target(f->levels[i]);
    }
    if (c.algorithm != Algorithm::Temporal) {
        destroy_target(f->history);
        f->historyValid = false;
    }
    if (!c.bgActive()) {
        destroy_target(f->bgRender);
        destroy_target(f->merged);
    }
    if (!(c.mask.isActive() && c.mask.type == MaskType::Source)) {
        destroy_target(f->maskRender);
    }
    if (!useScale) {
        destroy_target(f->downscale);
    }
}

gs_effect_t *load_effect(const char *rel)
{
    char *path = obs_module_file(rel);
    if (!path) {
        blog(LOG_ERROR, "[obs-plexus-blur] missing shader file: %s", rel);
        return nullptr;
    }
    char *err = nullptr;
    gs_effect_t *fx = gs_effect_create_from_file(path, &err);
    if (!fx) {
        blog(LOG_ERROR, "[obs-plexus-blur] shader compile failed '%s': %s", path,
             err ? err : "unknown error");
    }
    bfree(err);
    bfree(path);
    return fx;
}

void load_graphics(BlurFilter *f)
{
    obs_enter_graphics();
    f->blurEffect = load_effect("shaders/blur.effect");
    f->boxEffect = load_effect("shaders/box.effect");
    f->tentEffect = load_effect("shaders/tent.effect");
    f->bilateralEffect = load_effect("shaders/bilateral.effect");
    f->pixelateEffect = load_effect("shaders/pixelate.effect");
    f->temporalEffect = load_effect("shaders/temporal.effect");
    f->compositeEffect = load_effect("shaders/composite.effect");
    f->copyEffect = load_effect("shaders/copy.effect");

    if (f->blurEffect) {
        auto *e = f->blurEffect;
        f->blurImage = gs_effect_get_param_by_name(e, "image");
        f->blurSecondImage = gs_effect_get_param_by_name(e, "second_image");
        f->blurTexel = gs_effect_get_param_by_name(e, "texel_size");
        f->blurDirection = gs_effect_get_param_by_name(e, "direction");
        f->blurRadius = gs_effect_get_param_by_name(e, "radius");
        f->blurEdgeMode = gs_effect_get_param_by_name(e, "edge_mode");
        f->blurCenterWeight = gs_effect_get_param_by_name(e, "center_weight");
        f->blurPairCount = gs_effect_get_param_by_name(e, "pair_count");
        f->blurOffsets = gs_effect_get_param_by_name(e, "sample_offsets");
        f->blurWeights = gs_effect_get_param_by_name(e, "sample_weights");
        f->blurMixRatio = gs_effect_get_param_by_name(e, "mix_ratio");
        f->blurFrameSize = gs_effect_get_param_by_name(e, "frame_size");
        f->blurSampleCount = gs_effect_get_param_by_name(e, "sample_count");
        f->blurBokehOffsets = gs_effect_get_param_by_name(e, "bokeh_offsets");
        f->blurApertureBlades = gs_effect_get_param_by_name(e, "aperture_blades");
        f->blurApertureRotation = gs_effect_get_param_by_name(e, "aperture_rotation");
        f->blurBokehThreshold = gs_effect_get_param_by_name(e, "bokeh_threshold");
        f->blurBokehBoost = gs_effect_get_param_by_name(e, "bokeh_boost");
        f->blurCenter = gs_effect_get_param_by_name(e, "blur_center");
        f->blurFocusWidth = gs_effect_get_param_by_name(e, "focus_width");
        f->blurFocusFeather = gs_effect_get_param_by_name(e, "focus_feather");
        f->blurFocusDirection = gs_effect_get_param_by_name(e, "focus_direction");
    }
    if (f->boxEffect) {
        auto *e = f->boxEffect;
        f->boxImage = gs_effect_get_param_by_name(e, "image");
        f->boxTexel = gs_effect_get_param_by_name(e, "texel_size");
        f->boxDirection = gs_effect_get_param_by_name(e, "direction");
        f->boxRadius = gs_effect_get_param_by_name(e, "radius");
        f->boxEdgeMode = gs_effect_get_param_by_name(e, "edge_mode");
        f->boxFrameSize = gs_effect_get_param_by_name(e, "frame_size");
        f->boxCenter = gs_effect_get_param_by_name(e, "blur_center");
        f->boxFocusWidth = gs_effect_get_param_by_name(e, "focus_width");
        f->boxFocusFeather = gs_effect_get_param_by_name(e, "focus_feather");
        f->boxFocusDirection = gs_effect_get_param_by_name(e, "focus_direction");
    }
    if (f->tentEffect) {
        auto *e = f->tentEffect;
        f->tentImage = gs_effect_get_param_by_name(e, "image");
        f->tentTexel = gs_effect_get_param_by_name(e, "texel_size");
        f->tentDirection = gs_effect_get_param_by_name(e, "direction");
        f->tentRadius = gs_effect_get_param_by_name(e, "radius");
        f->tentEdgeMode = gs_effect_get_param_by_name(e, "edge_mode");
    }
    if (f->bilateralEffect) {
        auto *e = f->bilateralEffect;
        f->bilateralImage = gs_effect_get_param_by_name(e, "image");
        f->bilateralTexel = gs_effect_get_param_by_name(e, "texel_size");
        f->bilateralDirection = gs_effect_get_param_by_name(e, "direction");
        f->bilateralRadius = gs_effect_get_param_by_name(e, "radius");
        f->bilateralEdgeMode = gs_effect_get_param_by_name(e, "edge_mode");
        f->bilateralSampleCount = gs_effect_get_param_by_name(e, "sample_count");
        f->bilateralEdgeTolerance = gs_effect_get_param_by_name(e, "edge_tolerance");
    }
    if (f->pixelateEffect) {
        auto *e = f->pixelateEffect;
        f->pixelateImage = gs_effect_get_param_by_name(e, "image");
        f->pixelateRadius = gs_effect_get_param_by_name(e, "radius");
        f->pixelateFrameSize = gs_effect_get_param_by_name(e, "frame_size");
        f->pixelateShape = gs_effect_get_param_by_name(e, "pixel_shape");
        f->pixelateSmoothing = gs_effect_get_param_by_name(e, "pixel_smoothing");
        f->pixelateRotation = gs_effect_get_param_by_name(e, "rotation");
    }
    if (f->temporalEffect) {
        auto *e = f->temporalEffect;
        f->temporalCurrent = gs_effect_get_param_by_name(e, "current_image");
        f->temporalHistory = gs_effect_get_param_by_name(e, "history_image");
        f->temporalPersistence = gs_effect_get_param_by_name(e, "persistence");
        f->temporalRejection = gs_effect_get_param_by_name(e, "rejection_threshold");
    }
    if (f->copyEffect) {
        f->copyImage = gs_effect_get_param_by_name(f->copyEffect, "filtered_image");
        f->copyBg = gs_effect_get_param_by_name(f->copyEffect, "bg_image");
    }
    f->compositeParams.resolve(f->compositeEffect);
    obs_leave_graphics();
}

void destroy_graphics(BlurFilter *f)
{
    obs_enter_graphics();
    gs_effect_destroy(f->blurEffect);
    gs_effect_destroy(f->boxEffect);
    gs_effect_destroy(f->tentEffect);
    gs_effect_destroy(f->bilateralEffect);
    gs_effect_destroy(f->pixelateEffect);
    gs_effect_destroy(f->temporalEffect);
    gs_effect_destroy(f->compositeEffect);
    gs_effect_destroy(f->copyEffect);
    if (f->maskImageLoaded) {
        gs_image_file_ex_free(&f->maskImageFile);
        f->maskImageLoaded = false;
    }
    destroy_all_targets(f);
    obs_leave_graphics();
}

// Executed STRICTLY on the graphics thread (zero UI-thread GPU races!).
void sync_mask_image_on_gfx(BlurFilter *f, const FilterSnapshot &cfg)
{
    bool dirty = false;
    std::string desired;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        if (!f->maskImageDirty)
            return;
        dirty = true;
        desired = f->desiredMaskImagePath;
        f->maskImageDirty = false;
    }
    if (!dirty)
        return;

    if (!cfg.mask.isActive() || cfg.mask.type != MaskType::Image || desired.empty()) {
        if (f->maskImageLoaded) {
            gs_image_file_ex_free(&f->maskImageFile);
            f->maskImageLoaded = false;
            f->loadedMaskImagePath.clear();
        }
        return;
    }
    if (f->maskImageLoaded && f->loadedMaskImagePath == desired)
        return;

    if (f->maskImageLoaded) {
        gs_image_file_ex_free(&f->maskImageFile);
        f->maskImageLoaded = false;
    }
    gs_image_file_ex_init(&f->maskImageFile, desired.c_str(), GS_IMAGE_ALPHA_STRAIGHT);
    gs_image_file_ex_init_texture(&f->maskImageFile);
    f->maskImageLoaded = f->maskImageFile.loaded;
    f->loadedMaskImagePath = desired;
}

FilterSnapshot read_snapshot(obs_data_t *settings)
{
    FilterSnapshot s;
    s.algorithm = static_cast<Algorithm>(obs_data_get_int(settings, kAlgorithm));
    s.type = static_cast<BlurType>(obs_data_get_int(settings, kType));
    if (!supports_type(s.algorithm, s.type))
        s.type = BlurType::Area;
    s.radius = static_cast<float>(obs_data_get_double(settings, kRadius));
    s.mix = std::clamp(static_cast<float>(obs_data_get_double(settings, kMix)) * 0.01f, 0.0f, 1.0f);
    s.blendMode = static_cast<BlendMode>(std::clamp<long long>(obs_data_get_int(settings, kBlendMode), 0, 3));
    s.processingScale = static_cast<ProcessingScale>(
        std::clamp<long long>(obs_data_get_int(settings, kProcessingScale), 0, 2));
    s.edgeMode = static_cast<EdgeMode>(std::clamp<long long>(obs_data_get_int(settings, kEdgeMode), 0, 1));
    s.previewOverlay = obs_data_get_bool(settings, kPreviewOverlay);

    s.angle = static_cast<float>(obs_data_get_double(settings, kAngle));
    s.quality = static_cast<int>(obs_data_get_int(settings, kQuality));
    s.passes = static_cast<int>(obs_data_get_int(settings, kPasses));
    s.pixelShape = static_cast<PixelShape>(obs_data_get_int(settings, kPixelShape));
    s.pixelSmoothing = static_cast<float>(obs_data_get_double(settings, kPixelSmoothing));
    s.pixelRotation = static_cast<float>(obs_data_get_double(settings, kPixelRotation));
    s.temporalThreshold = static_cast<float>(obs_data_get_double(settings, kTemporalThreshold)) * 0.01f;
    s.bilateralTolerance = static_cast<float>(obs_data_get_double(settings, kBilateralTolerance)) * 0.01f;
    s.apertureBlades = static_cast<int>(obs_data_get_int(settings, kApertureBlades));
    s.apertureRotation = static_cast<float>(obs_data_get_double(settings, kApertureRotation));
    s.bokehThreshold = static_cast<float>(obs_data_get_double(settings, kBokehThreshold)) * 0.01f;
    s.bokehBoost = static_cast<float>(obs_data_get_double(settings, kBokehBoost));
    s.centerX = static_cast<float>(obs_data_get_double(settings, kCenterX)) * 0.01f;
    s.centerY = static_cast<float>(obs_data_get_double(settings, kCenterY)) * 0.01f;
    s.focusWidth = static_cast<float>(obs_data_get_double(settings, kFocusWidth)) * 0.01f;
    s.focusFeather = static_cast<float>(obs_data_get_double(settings, kFocusFeather)) * 0.01f;

    s.bgMode = static_cast<BackgroundMode>(obs_data_get_int(settings, kBgMode));
    if (obs_data_has_user_value(settings, kBgEnabled))
        s.bgEnabled = obs_data_get_bool(settings, kBgEnabled);
    else
        s.bgEnabled = (s.bgMode != BackgroundMode::None);
    const char *bg = obs_data_get_string(settings, kBgSource);
    s.bgSourceName = bg ? bg : "";
    if (s.bgSourceName.empty() || s.bgMode == BackgroundMode::None)
        s.bgEnabled = false;

    s.glass.enabled = obs_data_get_bool(settings, kGlassEnabled);
    s.glass.tintColorObs = static_cast<uint32_t>(obs_data_get_int(settings, kGlassTintColor));
    s.glass.tintOpacity = static_cast<float>(obs_data_get_double(settings, kGlassTintOpacity));
    s.glass.grain = static_cast<float>(obs_data_get_double(settings, kGlassGrain));
    s.glass.prism = static_cast<float>(obs_data_get_double(settings, kGlassPrism));
    s.glass.borderWidth = static_cast<float>(obs_data_get_double(settings, kGlassBorderWidth));
    s.glass.borderOpacity = static_cast<float>(obs_data_get_double(settings, kGlassBorderOpacity));
    s.glass.sheen = static_cast<float>(obs_data_get_double(settings, kGlassSheen));

    s.mask = readMaskSettings(settings);
    return s;
}

void blur_update(void *data, obs_data_t *settings)
{
    auto *f = static_cast<BlurFilter *>(data);
    FilterSnapshot snap = read_snapshot(settings);
    std::lock_guard<std::mutex> lk(f->configMutex);
    f->desiredMaskImagePath = (snap.mask.isActive() && snap.mask.type == MaskType::Image)
                                  ? snap.mask.imagePath
                                  : "";
    f->maskImageDirty = true;
    f->pending = std::move(snap);
}

void *blur_create(obs_data_t *settings, obs_source_t *source)
{
    auto *f = new BlurFilter();
    f->source = source;
    load_graphics(f);
    blur_update(f, settings);
    return f;
}

void blur_destroy(void *data)
{
    auto *f = static_cast<BlurFilter *>(data);
    destroy_graphics(f);
    delete f;
}

void blur_defaults(obs_data_t *settings)
{
    obs_data_set_default_int(settings, kPreset, 0);
    obs_data_set_default_int(settings, kAlgorithm, static_cast<int>(Algorithm::DualKawase));
    obs_data_set_default_int(settings, kType, static_cast<int>(BlurType::Area));
    obs_data_set_default_double(settings, kRadius, 12.0);
    obs_data_set_default_double(settings, kMix, 100.0);
    obs_data_set_default_bool(settings, kShowAdvanced, false);
    obs_data_set_default_int(settings, kBlendMode, static_cast<int>(BlendMode::Normal));
    obs_data_set_default_int(settings, kProcessingScale, static_cast<int>(ProcessingScale::Full));
    obs_data_set_default_int(settings, kEdgeMode, static_cast<int>(EdgeMode::Clamp));
    obs_data_set_default_bool(settings, kPreviewOverlay, false);

    obs_data_set_default_double(settings, kAngle, 0.0);
    obs_data_set_default_int(settings, kQuality, 1);
    obs_data_set_default_int(settings, kPasses, 1);
    obs_data_set_default_int(settings, kPixelShape, static_cast<int>(PixelShape::Square));
    obs_data_set_default_double(settings, kPixelSmoothing, 8.0);
    obs_data_set_default_double(settings, kPixelRotation, 0.0);
    obs_data_set_default_double(settings, kTemporalThreshold, 100.0);
    obs_data_set_default_double(settings, kBilateralTolerance, 15.0);
    obs_data_set_default_int(settings, kApertureBlades, 0);
    obs_data_set_default_double(settings, kApertureRotation, 0.0);
    obs_data_set_default_double(settings, kBokehThreshold, 65.0);
    obs_data_set_default_double(settings, kBokehBoost, 3.5);
    obs_data_set_default_double(settings, kCenterX, 50.0);
    obs_data_set_default_double(settings, kCenterY, 50.0);
    obs_data_set_default_double(settings, kFocusWidth, 20.0);
    obs_data_set_default_double(settings, kFocusFeather, 30.0);

    obs_data_set_default_bool(settings, kBgEnabled, false);
    obs_data_set_default_int(settings, kBgMode, static_cast<int>(BackgroundMode::BlurBgOnly));

    obs_data_set_default_bool(settings, kGlassEnabled, false);
    obs_data_set_default_int(settings, kGlassTintColor, 0xFF0E0C0B);
    obs_data_set_default_double(settings, kGlassTintOpacity, 35.0);
    obs_data_set_default_double(settings, kGlassGrain, 20.0);
    obs_data_set_default_double(settings, kGlassPrism, 0.0);
    obs_data_set_default_double(settings, kGlassBorderWidth, 1.5);
    obs_data_set_default_double(settings, kGlassBorderOpacity, 18.0);
    obs_data_set_default_double(settings, kGlassSheen, 22.0);
    addMaskDefaults(settings);
}

void update_visibility(obs_properties_t *props, obs_data_t *settings)
{
    const auto algo = static_cast<Algorithm>(obs_data_get_int(settings, kAlgorithm));
    const auto type = static_cast<BlurType>(obs_data_get_int(settings, kType));
    const bool g = algo == Algorithm::Gaussian;
    const bool b = algo == Algorithm::Box;
    const bool t = algo == Algorithm::Tent;
    const bool bi = algo == Algorithm::Bilateral;
    const bool px = algo == Algorithm::Pixelate;
    const bool tmp = algo == Algorithm::Temporal;
    const bool bk = algo == Algorithm::Bokeh;
    const bool dk = algo == Algorithm::DualKawase;

    const bool hasAngle = (g && type == BlurType::Cross) || ((g || t) && type == BlurType::Motion) ||
                          ((g || b || t || bi) && type == BlurType::Directional) ||
                          ((g || b) && type == BlurType::TiltShift);
    const bool centered =
        (g && (type == BlurType::Zoom || type == BlurType::Spin ||
               type == BlurType::TiltShift || type == BlurType::RadialFocus)) ||
        (b && (type == BlurType::Zoom || type == BlurType::TiltShift));
    const bool focused =
        ((g || b) && type == BlurType::TiltShift) || (g && type == BlurType::RadialFocus);

    // Basic Blur Group
    if (obs_property_t *gp = obs_properties_get(props, "blur_group")) {
        if (obs_properties_t *blur = obs_property_group_content(gp)) {
            auto setVis = [blur](const char *k, bool v) {
                if (obs_property_t *p = obs_properties_get(blur, k))
                    obs_property_set_visible(p, v);
            };
            setVis(kType, algo_has_multiple_types(algo));
            setVis(kPixelShape, px);
            setVis(kAngle, hasAngle);
            setVis(kFocusWidth, focused);

            if (obs_property_t *amt = obs_properties_get(blur, kRadius)) {
                if (g)
                    obs_property_float_set_limits(amt, 0.0, 80.0, 0.1);
                else if (dk)
                    obs_property_float_set_limits(amt, 0.0, 512.0, 0.1);
                else if (px)
                    obs_property_float_set_limits(amt, 2.0, 256.0, 0.5);
                else if (tmp)
                    obs_property_float_set_limits(amt, 0.0, 99.5, 0.1);
                else if (bi)
                    obs_property_float_set_limits(amt, 0.0, 32.0, 0.1);
                else
                    obs_property_float_set_limits(amt, 0.0, 64.0, 0.1);
            }
        }
    }

    // Expandable Advanced Group (completely hidden when show_advanced is unchecked!)
    const bool showAdv = obs_data_get_bool(settings, kShowAdvanced);
    if (obs_property_t *advGp = obs_properties_get(props, "advanced_group")) {
        obs_property_set_visible(advGp, showAdv);
        if (obs_properties_t *adv = obs_property_group_content(advGp)) {
            auto setVis = [adv, showAdv](const char *k, bool v) {
                if (obs_property_t *p = obs_properties_get(adv, k))
                    obs_property_set_visible(p, showAdv && v);
            };
            setVis(kBlendMode, true);
            setVis(kProcessingScale, algo_supports_scaling(algo));
            setVis(kEdgeMode, g || dk || b || t || bi || bk);
            setVis(kQuality, g || dk || bi || bk);
            setVis(kPasses, b);
            setVis(kPixelSmoothing, px);
            setVis(kPixelRotation, px);
            setVis(kTemporalThreshold, tmp);
            setVis(kBilateralTolerance, bi);
            setVis(kApertureBlades, bk);
            setVis(kApertureRotation, bk);
            setVis(kBokehThreshold, bk);
            setVis(kBokehBoost, bk);
            setVis(kCenterX, centered);
            setVis(kCenterY, centered);
            setVis(kFocusFeather, focused);
            setVis(kPreviewOverlay, true);
        }
    }

    // Checkable Background Compositing Group
    if (obs_property_t *bggp = obs_properties_get(props, kBgEnabled)) {
        const auto rawMode = static_cast<BackgroundMode>(obs_data_get_int(settings, kBgMode));
        const bool bgEn = obs_data_has_user_value(settings, kBgEnabled)
                              ? obs_data_get_bool(settings, kBgEnabled)
                              : (rawMode != BackgroundMode::None);
        if (obs_properties_t *bg = obs_property_group_content(bggp)) {
            if (obs_property_t *mp = obs_properties_get(bg, kBgMode))
                obs_property_set_visible(mp, bgEn);
            if (obs_property_t *sp = obs_properties_get(bg, kBgSource))
                obs_property_set_visible(sp, bgEn);
        }
    }

    // Checkable Frosted Glass / Acrylic Group
    if (obs_property_t *ggp = obs_properties_get(props, kGlassEnabled)) {
        const bool en = obs_data_get_bool(settings, kGlassEnabled);
        if (obs_properties_t *gg = obs_property_group_content(ggp)) {
            for (const char *k : {kGlassTintColor, kGlassTintOpacity, kGlassGrain, kGlassPrism,
                                  kGlassBorderWidth, kGlassBorderOpacity, kGlassSheen}) {
                if (obs_property_t *p = obs_properties_get(gg, k))
                    obs_property_set_visible(p, en);
            }
        }
    }

    updateMaskVisibility(props, settings);
}

bool refresh_type_list(obs_properties_t *props, obs_data_t *settings)
{
    obs_properties_t *blur = props;
    if (obs_property_t *gp = obs_properties_get(props, "blur_group"))
        blur = obs_property_group_content(gp);
    if (!blur)
        return false;
    obs_property_t *tp = obs_properties_get(blur, kType);
    if (!tp)
        return false;
    const auto algo = static_cast<Algorithm>(obs_data_get_int(settings, kAlgorithm));
    const int cur = static_cast<int>(obs_data_get_int(settings, kType));
    obs_property_list_clear(tp);
    obs_property_list_add_int(tp, obs_module_text("BlurType.Area"), static_cast<int>(BlurType::Area));
    if (supports_type(algo, BlurType::Directional))
        obs_property_list_add_int(tp, obs_module_text("BlurType.Directional"), static_cast<int>(BlurType::Directional));
    if (supports_type(algo, BlurType::Motion))
        obs_property_list_add_int(tp, obs_module_text("BlurType.Motion"), static_cast<int>(BlurType::Motion));
    if (supports_type(algo, BlurType::Zoom))
        obs_property_list_add_int(tp, obs_module_text("BlurType.Zoom"), static_cast<int>(BlurType::Zoom));
    if (supports_type(algo, BlurType::Spin))
        obs_property_list_add_int(tp, obs_module_text("BlurType.Spin"), static_cast<int>(BlurType::Spin));
    if (supports_type(algo, BlurType::TiltShift))
        obs_property_list_add_int(tp, obs_module_text("BlurType.TiltShift"), static_cast<int>(BlurType::TiltShift));
    if (supports_type(algo, BlurType::RadialFocus))
        obs_property_list_add_int(tp, obs_module_text("BlurType.RadialFocus"), static_cast<int>(BlurType::RadialFocus));
    if (supports_type(algo, BlurType::Cross))
        obs_property_list_add_int(tp, obs_module_text("BlurType.Cross"), static_cast<int>(BlurType::Cross));
    if (!supports_type(algo, static_cast<BlurType>(cur)))
        obs_data_set_int(settings, kType, static_cast<int>(BlurType::Area));
    return true;
}

bool on_preset_changed(obs_properties_t *props, obs_property_t *, obs_data_t *settings)
{
    const auto id = static_cast<uint32_t>(obs_data_get_int(settings, kPreset));
    if (id == 0)
        return false;
    BlurPreset p{};
    if (!blur_get_preset(id, &p))
        return false;

    // Update algorithm/type & slider limits FIRST so kRadius is never clamped by the previous algorithm.
    obs_data_set_int(settings, kAlgorithm, p.algorithm);
    obs_data_set_int(settings, kType, p.blur_type);
    refresh_type_list(props, settings);
    update_visibility(props, settings);

    obs_data_set_double(settings, kRadius, p.radius);
    obs_data_set_double(settings, kMix, p.mix);
    obs_data_set_int(settings, kBlendMode, p.blend_mode);
    obs_data_set_int(settings, kProcessingScale, p.processing_scale);
    obs_data_set_int(settings, kEdgeMode, p.edge_mode);
    obs_data_set_int(settings, kQuality, p.quality);
    obs_data_set_int(settings, kPasses, p.passes);
    obs_data_set_int(settings, kPixelShape, p.pixel_shape);
    obs_data_set_int(settings, kApertureBlades, p.aperture_blades);
    obs_data_set_double(settings, kBokehThreshold, p.bokeh_threshold);
    obs_data_set_double(settings, kBokehBoost, p.bokeh_boost);
    obs_data_set_double(settings, kTemporalThreshold, p.temporal_threshold);
    obs_data_set_double(settings, kFocusWidth, p.focus_width);
    obs_data_set_double(settings, kFocusFeather, p.focus_feather);

    // Preset hygiene: reset neutral defaults so leftover tweaks never bleed across presets.
    obs_data_set_double(settings, kAngle, 0.0);
    obs_data_set_double(settings, kCenterX, 50.0);
    obs_data_set_double(settings, kCenterY, 50.0);
    obs_data_set_double(settings, kPixelRotation, 0.0);
    obs_data_set_double(settings, kApertureRotation, 0.0);
    obs_data_set_bool(settings, kPreviewOverlay, false);
    obs_data_set_bool(settings, kBgEnabled, false);

    const bool maskOn = (p.mask_type != 0);
    obs_data_set_bool(settings, "mask_enabled", maskOn);
    obs_data_set_int(settings, "mask_type", maskOn ? p.mask_type : static_cast<int>(MaskType::Rectangle));
    obs_data_set_bool(settings, "mask_invert", false);
    obs_data_set_double(settings, "mask_width", p.mask_width);
    obs_data_set_double(settings, "mask_height", p.mask_height);
    obs_data_set_double(settings, "mask_corner_radius", p.mask_corner_radius);
    obs_data_set_double(settings, "mask_feather", p.mask_feather);

    obs_data_set_bool(settings, kGlassEnabled, p.glass_enabled);
    obs_data_set_int(settings, kGlassTintColor, argb_to_obs_abgr(p.glass_tint_argb));
    obs_data_set_double(settings, kGlassTintOpacity, p.glass_tint_opacity);
    obs_data_set_double(settings, kGlassGrain, p.glass_grain);
    obs_data_set_double(settings, kGlassPrism, p.glass_prism);
    obs_data_set_double(settings, kGlassBorderWidth, p.glass_border_width);
    obs_data_set_double(settings, kGlassBorderOpacity, p.glass_border_opacity);
    obs_data_set_double(settings, kGlassSheen, p.glass_sheen);

    update_visibility(props, settings);
    return true;
}

bool on_algo_or_type_changed(obs_properties_t *props, obs_property_t *, obs_data_t *settings)
{
    refresh_type_list(props, settings);
    update_visibility(props, settings);
    return true;
}

bool on_bg_enabled_changed(obs_properties_t *props, obs_property_t *, obs_data_t *settings)
{
    if (obs_data_get_bool(settings, kBgEnabled) &&
        static_cast<BackgroundMode>(obs_data_get_int(settings, kBgMode)) == BackgroundMode::None) {
        obs_data_set_int(settings, kBgMode, static_cast<int>(BackgroundMode::BlurBgOnly));
    }
    update_visibility(props, settings);
    return true;
}

bool on_simple_vis_changed(obs_properties_t *props, obs_property_t *, obs_data_t *settings)
{
    update_visibility(props, settings);
    return true;
}

obs_properties_t *blur_properties(void *)
{
    obs_properties_t *props = obs_properties_create();

    // Quick Preset selector
    obs_property_t *preset = obs_properties_add_list(props, kPreset, obs_module_text("Preset"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(preset, obs_module_text("Preset.Custom"), 0);
    obs_property_list_add_int(preset, obs_module_text("Preset.CleanWebcam"), 1);
    obs_property_list_add_int(preset, obs_module_text("Preset.FrostedGlass"), 2);
    obs_property_list_add_int(preset, obs_module_text("Preset.CinemaBokeh"), 3);
    obs_property_list_add_int(preset, obs_module_text("Preset.PrivacyPixelate"), 4);
    obs_property_list_add_int(preset, obs_module_text("Preset.SpeedZoom"), 5);
    obs_property_list_add_int(preset, obs_module_text("Preset.TiltShift"), 6);
    obs_property_list_add_int(preset, obs_module_text("Preset.GhostTrail"), 7);
    obs_property_list_add_int(preset, obs_module_text("Preset.OrtonGlow"), 8);
    obs_property_list_add_int(preset, obs_module_text("Preset.PrismGlass"), 9);
    obs_property_set_modified_callback(preset, on_preset_changed);

    // Basic Blur Settings Group (always visible, minimal clutter!)
    obs_properties_t *basic = obs_properties_create();
    obs_property_t *algo = obs_properties_add_list(basic, kAlgorithm, obs_module_text("Algorithm"),
                                                   OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(algo, obs_module_text("Algorithm.Gaussian"), static_cast<int>(Algorithm::Gaussian));
    obs_property_list_add_int(algo, obs_module_text("Algorithm.DualKawase"), static_cast<int>(Algorithm::DualKawase));
    obs_property_list_add_int(algo, obs_module_text("Algorithm.Box"), static_cast<int>(Algorithm::Box));
    obs_property_list_add_int(algo, obs_module_text("Algorithm.Pixelate"), static_cast<int>(Algorithm::Pixelate));
    obs_property_list_add_int(algo, obs_module_text("Algorithm.Temporal"), static_cast<int>(Algorithm::Temporal));
    obs_property_list_add_int(algo, obs_module_text("Algorithm.Tent"), static_cast<int>(Algorithm::Tent));
    obs_property_list_add_int(algo, obs_module_text("Algorithm.Bilateral"), static_cast<int>(Algorithm::Bilateral));
    obs_property_list_add_int(algo, obs_module_text("Algorithm.Bokeh"), static_cast<int>(Algorithm::Bokeh));
    obs_property_set_modified_callback(algo, on_algo_or_type_changed);

    obs_property_t *type = obs_properties_add_list(basic, kType, obs_module_text("BlurType"),
                                                   OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(type, obs_module_text("BlurType.Area"), 0);
    obs_property_set_modified_callback(type, on_simple_vis_changed);

    obs_properties_add_float_slider(basic, kRadius, obs_module_text("Radius"), 0.0, 512.0, 0.1);
    obs_properties_add_float_slider(basic, kMix, obs_module_text("Mix"), 0.0, 100.0, 0.5);

    obs_property_t *pshape = obs_properties_add_list(basic, kPixelShape, obs_module_text("PixelShape"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(pshape, obs_module_text("PixelShape.Square"), 0);
    obs_property_list_add_int(pshape, obs_module_text("PixelShape.Hexagon"), 1);
    obs_property_list_add_int(pshape, obs_module_text("PixelShape.Circle"), 2);
    obs_property_list_add_int(pshape, obs_module_text("PixelShape.Triangle"), 3);
    obs_property_list_add_int(pshape, obs_module_text("PixelShape.Diamond"), 4);
    obs_property_list_add_int(pshape, obs_module_text("PixelShape.Voronoi"), 5);

    obs_properties_add_float_slider(basic, kAngle, obs_module_text("Angle"), -180.0, 180.0, 0.1);
    obs_properties_add_float_slider(basic, kFocusWidth, obs_module_text("FocusWidth"), 0.0, 100.0, 0.1);
    obs_properties_add_group(props, "blur_group", obs_module_text("Blur.Group"), OBS_GROUP_NORMAL, basic);

    // Expandable Advanced Tuning Toggle + Group (collapsed completely by default!)
    obs_property_t *advToggle = obs_properties_add_bool(props, kShowAdvanced,
                                                        obs_module_text("ShowAdvanced"));
    obs_property_set_modified_callback(advToggle, on_simple_vis_changed);

    obs_properties_t *adv = obs_properties_create();
    obs_property_t *bm = obs_properties_add_list(adv, kBlendMode, obs_module_text("BlendMode"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(bm, obs_module_text("BlendMode.Normal"), static_cast<int>(BlendMode::Normal));
    obs_property_list_add_int(bm, obs_module_text("BlendMode.DreamyGlow"), static_cast<int>(BlendMode::DreamyGlow));
    obs_property_list_add_int(bm, obs_module_text("BlendMode.OrtonGlow"), static_cast<int>(BlendMode::OrtonGlow));
    obs_property_list_add_int(bm, obs_module_text("BlendMode.Lighten"), static_cast<int>(BlendMode::Lighten));

    obs_property_t *ps = obs_properties_add_list(adv, kProcessingScale,
                                                 obs_module_text("ProcessingScale"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(ps, obs_module_text("ProcessingScale.Full"), static_cast<int>(ProcessingScale::Full));
    obs_property_list_add_int(ps, obs_module_text("ProcessingScale.Half"), static_cast<int>(ProcessingScale::Half));
    obs_property_list_add_int(ps, obs_module_text("ProcessingScale.Quarter"), static_cast<int>(ProcessingScale::Quarter));

    obs_property_t *em = obs_properties_add_list(adv, kEdgeMode, obs_module_text("EdgeMode"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(em, obs_module_text("EdgeMode.Clamp"), static_cast<int>(EdgeMode::Clamp));
    obs_property_list_add_int(em, obs_module_text("EdgeMode.Transparent"), static_cast<int>(EdgeMode::Transparent));

    obs_property_t *qual = obs_properties_add_list(adv, kQuality, obs_module_text("Quality"),
                                                   OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(qual, obs_module_text("Quality.Performance"), 0);
    obs_property_list_add_int(qual, obs_module_text("Quality.Balanced"), 1);
    obs_property_list_add_int(qual, obs_module_text("Quality.Quality"), 2);
    obs_properties_add_int_slider(adv, kPasses, obs_module_text("Passes"), 1, 5, 1);

    obs_properties_add_float_slider(adv, kPixelSmoothing, obs_module_text("PixelSmoothing"), 0.0, 50.0, 0.1);
    obs_properties_add_float_slider(adv, kPixelRotation, obs_module_text("PixelRotation"), -180.0, 180.0, 0.1);
    obs_properties_add_float_slider(adv, kTemporalThreshold, obs_module_text("TemporalThreshold"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(adv, kBilateralTolerance, obs_module_text("BilateralTolerance"), 1.0, 100.0, 0.1);

    obs_property_t *blades = obs_properties_add_list(adv, kApertureBlades, obs_module_text("ApertureShape"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(blades, obs_module_text("ApertureShape.Circle"), 0);
    obs_property_list_add_int(blades, obs_module_text("ApertureShape.Triangle"), 3);
    obs_property_list_add_int(blades, obs_module_text("ApertureShape.Square"), 4);
    obs_property_list_add_int(blades, obs_module_text("ApertureShape.Pentagon"), 5);
    obs_property_list_add_int(blades, obs_module_text("ApertureShape.Hexagon"), 6);
    obs_property_list_add_int(blades, obs_module_text("ApertureShape.Octagon"), 8);
    obs_properties_add_float_slider(adv, kApertureRotation, obs_module_text("ApertureRotation"), -180.0, 180.0, 0.1);
    obs_properties_add_float_slider(adv, kBokehThreshold, obs_module_text("BokehThreshold"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kBokehBoost, obs_module_text("BokehBoost"), 0.0, 12.0, 0.1);

    obs_properties_add_float_slider(adv, kCenterX, obs_module_text("CenterX"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(adv, kCenterY, obs_module_text("CenterY"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(adv, kFocusFeather, obs_module_text("FocusFeather"), 0.1, 100.0, 0.1);
    obs_properties_add_bool(adv, kPreviewOverlay, obs_module_text("PreviewOverlay"));
    obs_properties_add_group(props, "advanced_group", obs_module_text("Advanced.Group"),
                             OBS_GROUP_NORMAL, adv);

    // Checkable Background Compositing Group
    obs_properties_t *bgg = obs_properties_create();
    obs_property_t *bgm = obs_properties_add_list(bgg, kBgMode, obs_module_text("Background.Mode"),
                                                  OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(bgm, obs_module_text("Background.Mode.CompositeBehind"),
                              static_cast<int>(BackgroundMode::CompositeBehind));
    obs_property_list_add_int(bgm, obs_module_text("Background.Mode.BlurBgOnly"),
                              static_cast<int>(BackgroundMode::BlurBgOnly));
    obs_property_t *bgs = obs_properties_add_list(bgg, kBgSource, obs_module_text("Background.Source"),
                                                  OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    addVideoSourceListEntries(bgs);
    obs_property_t *bggp = obs_properties_add_group(props, kBgEnabled,
                                                    obs_module_text("Background.Group"),
                                                    OBS_GROUP_CHECKABLE, bgg);
    obs_property_set_modified_callback(bggp, on_bg_enabled_changed);

    // Checkable Frosted Glass / Acrylic Group (uses kGlassEnabled for 100% v1.0.0 compat!)
    obs_properties_t *gg = obs_properties_create();
    obs_properties_add_color_alpha(gg, kGlassTintColor, obs_module_text("Glass.TintColor"));
    obs_properties_add_float_slider(gg, kGlassTintOpacity, obs_module_text("Glass.TintOpacity"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(gg, kGlassGrain, obs_module_text("Glass.Grain"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(gg, kGlassPrism, obs_module_text("Glass.Prism"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(gg, kGlassBorderWidth, obs_module_text("Glass.BorderWidth"), 0.0, 8.0, 0.1);
    obs_properties_add_float_slider(gg, kGlassBorderOpacity, obs_module_text("Glass.BorderOpacity"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(gg, kGlassSheen, obs_module_text("Glass.Sheen"), 0.0, 100.0, 0.5);
    obs_property_t *ggp = obs_properties_add_group(props, kGlassEnabled,
                                                   obs_module_text("Glass.Group"),
                                                   OBS_GROUP_CHECKABLE, gg);
    obs_property_set_modified_callback(ggp, on_simple_vis_changed);

    // Checkable Effect Mask Group
    addMaskProperties(props);
    return props;
}

void blur_tick(void *data, float)
{
    auto *f = static_cast<BlurFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    const uint32_t w = target ? obs_source_get_base_width(target) : 0;
    const uint32_t h = target ? obs_source_get_base_height(target) : 0;
    if (w != f->width || h != f->height)
        f->historyValid = false;
    f->width = w;
    f->height = h;
}

enum gs_color_space blur_get_color_space(void *data, size_t count,
                                         const enum gs_color_space *preferred)
{
    auto *f = static_cast<BlurFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    if (!target)
        return GS_CS_SRGB;
    return obs_source_get_color_space(target, count, preferred);
}

bool render_pass(gs_texrender_t *&dst_slot, gs_texture_t *src, gs_effect_t *fx,
                 const char *tech, uint32_t w, uint32_t h, enum gs_color_format fmt)
{
    if (!src || !fx || w == 0 || h == 0)
        return false;
    gs_texrender_t *dst = ensure_target(dst_slot, fmt);
    gs_texrender_reset(dst);
    if (!gs_texrender_begin(dst, w, h))
        return false;
    const vec4 zero = {0.0f, 0.0f, 0.0f, 0.0f};
    gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
    gs_ortho(0.0f, static_cast<float>(w), 0.0f, static_cast<float>(h), -100.0f, 100.0f);
    while (gs_effect_loop(fx, tech))
        gs_draw_sprite(src, 0, w, h);
    gs_blend_state_pop();
    gs_texrender_end(dst);
    return true;
}

// Safely renders an external OBS source/scene into a render target with cycle-recursion guard.
gs_texture_t *render_external_source(BlurFilter *f, gs_texrender_t *&slot, const std::string &name)
{
    if (name.empty())
        return nullptr;
    obs_source_t *ext = obs_get_source_by_name(name.c_str());
    if (!ext)
        return nullptr;
    obs_source_t *parent = obs_filter_get_parent(f->source);
    if (ext == parent || ext == f->source || obs_source_removed(ext) ||
        g_active_render_set.count(ext) > 0) {
        obs_source_release(ext);
        return nullptr;
    }
    const uint32_t sw = obs_source_get_width(ext);
    const uint32_t sh = obs_source_get_height(ext);
    if (sw == 0 || sh == 0) {
        obs_source_release(ext);
        return nullptr;
    }

    gs_texrender_t *dst = ensure_target(slot, f->targetFormat);
    gs_texrender_reset(dst);
    if (!gs_texrender_begin(dst, f->width, f->height)) {
        obs_source_release(ext);
        return nullptr;
    }

    g_active_render_set.insert(ext);
    const vec4 zero = {0.0f, 0.0f, 0.0f, 0.0f};
    gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
    gs_ortho(0.0f, static_cast<float>(f->width), 0.0f, static_cast<float>(f->height), -100.0f, 100.0f);
    gs_matrix_push();
    gs_matrix_scale3f(static_cast<float>(f->width) / static_cast<float>(sw),
                      static_cast<float>(f->height) / static_cast<float>(sh), 1.0f);
    obs_source_video_render(ext);
    gs_matrix_pop();
    gs_blend_state_pop();
    gs_texrender_end(dst);
    g_active_render_set.erase(ext);
    obs_source_release(ext);
    return gs_texrender_get_texture(dst);
}

bool capture_input(BlurFilter *f)
{
    if (!obs_source_process_filter_begin(f->source, f->targetFormat, OBS_ALLOW_DIRECT_RENDERING))
        return false;
    gs_texrender_t *dst = ensure_target(f->input, f->targetFormat);
    gs_texrender_reset(dst);
    if (!gs_texrender_begin(dst, f->width, f->height)) {
        obs_source_skip_video_filter(f->source);
        return false;
    }
    const vec4 zero = {0.0f, 0.0f, 0.0f, 0.0f};
    gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
    gs_ortho(0.0f, static_cast<float>(f->width), 0.0f, static_cast<float>(f->height), -100.0f, 100.0f);
    obs_source_process_filter_tech_end(f->source, obs_get_base_effect(OBS_EFFECT_DEFAULT),
                                       f->width, f->height, "Draw");
    gs_blend_state_pop();
    gs_texrender_end(dst);
    return true;
}

const BlurGaussianKernel *get_cached_gaussian(BlurFilter *f, float sigma, int quality)
{
    if (!f->gaussianCacheValid || std::fabs(f->cachedGaussianSigma - sigma) > 1e-4f ||
        f->cachedGaussianQuality != quality) {
        if (!blur_build_gaussian_kernel(sigma, quality, &f->cachedGaussian))
            return nullptr;
        f->cachedGaussianSigma = sigma;
        f->cachedGaussianQuality = quality;
        f->gaussianCacheValid = true;
    }
    return &f->cachedGaussian;
}

const BlurBokehTapSet *get_cached_bokeh(BlurFilter *f, int quality)
{
    if (!f->bokehCacheValid || f->cachedBokehQuality != quality) {
        if (!blur_build_bokeh_taps(quality, &f->cachedBokeh))
            return nullptr;
        f->cachedBokehQuality = quality;
        f->bokehCacheValid = true;
    }
    return &f->cachedBokeh;
}

const BlurKawasePlan *get_cached_kawase(BlurFilter *f, float radius, int quality, uint32_t w, uint32_t h)
{
    if (!f->kawaseCacheValid || std::fabs(f->cachedKawaseRadius - radius) > 1e-4f ||
        f->cachedKawaseQuality != quality || f->cachedKawaseW != w || f->cachedKawaseH != h) {
        if (!blur_plan_dual_kawase(radius, quality, w, h, &f->cachedKawase))
            return nullptr;
        f->cachedKawaseRadius = radius;
        f->cachedKawaseQuality = quality;
        f->cachedKawaseW = w;
        f->cachedKawaseH = h;
        f->kawaseCacheValid = true;
    }
    return &f->cachedKawase;
}

gs_texture_t *run_gaussian(BlurFilter *f, const FilterSnapshot &c, gs_texture_t *src,
                           uint32_t rw, uint32_t rh, float effRadius)
{
    const BlurGaussianKernel *k = get_cached_gaussian(f, effRadius, c.quality);
    if (!k)
        return nullptr;

    vec2 texel = {1.0f / static_cast<float>(rw), 1.0f / static_cast<float>(rh)};
    vec2 fs = {static_cast<float>(rw), static_cast<float>(rh)};
    vec2 center = {c.centerX, c.centerY};
    gs_effect_set_texture(f->blurImage, src);
    gs_effect_set_vec2(f->blurTexel, &texel);
    gs_effect_set_vec2(f->blurFrameSize, &fs);
    gs_effect_set_vec2(f->blurCenter, &center);
    gs_effect_set_float(f->blurRadius, effRadius);
    gs_effect_set_int(f->blurEdgeMode, static_cast<int>(c.edgeMode));
    gs_effect_set_float(f->blurCenterWeight, k->center_weight);
    gs_effect_set_int(f->blurPairCount, k->pair_count);
    gs_effect_set_val(f->blurOffsets, k->offsets, sizeof(k->offsets));
    gs_effect_set_val(f->blurWeights, k->weights, sizeof(k->weights));

    const float rad = c.angle * 0.01745329251994329577f;
    if (c.type == BlurType::Directional || c.type == BlurType::Motion) {
        vec2 dir = {std::cos(rad), std::sin(rad)};
        gs_effect_set_vec2(f->blurDirection, &dir);
        const char *tech = (c.type == BlurType::Motion) ? "GaussianMotion" : "Gaussian";
        return render_pass(f->ping, src, f->blurEffect, tech, rw, rh, f->targetFormat)
                   ? gs_texrender_get_texture(f->ping)
                   : nullptr;
    }
    if (c.type == BlurType::Cross) {
        vec2 d1 = {std::cos(rad), std::sin(rad)};
        vec2 d2 = {-std::sin(rad), std::cos(rad)};
        gs_effect_set_vec2(f->blurDirection, &d1);
        if (!render_pass(f->ping, src, f->blurEffect, "Gaussian", rw, rh, f->targetFormat))
            return nullptr;
        gs_effect_set_texture(f->blurImage, src);
        gs_effect_set_vec2(f->blurDirection, &d2);
        if (!render_pass(f->pong, src, f->blurEffect, "Gaussian", rw, rh, f->targetFormat))
            return nullptr;
        gs_texture_t *t1 = gs_texrender_get_texture(f->ping);
        gs_texture_t *t2 = gs_texrender_get_texture(f->pong);
        gs_effect_set_texture(f->blurImage, t1);
        gs_effect_set_texture(f->blurSecondImage, t2);
        gs_effect_set_float(f->blurMixRatio, 0.5f);
        return render_pass(f->levels[0], t1, f->blurEffect, "Mix", rw, rh, f->targetFormat)
                   ? gs_texrender_get_texture(f->levels[0])
                   : nullptr;
    }
    if (c.type == BlurType::Zoom || c.type == BlurType::Spin) {
        const char *tech = (c.type == BlurType::Zoom) ? "GaussianZoom" : "GaussianSpin";
        return render_pass(f->ping, src, f->blurEffect, tech, rw, rh, f->targetFormat)
                   ? gs_texrender_get_texture(f->ping)
                   : nullptr;
    }

    const char *tech = "Gaussian";
    if (c.type == BlurType::TiltShift || c.type == BlurType::RadialFocus) {
        vec2 normal = {-std::sin(rad), std::cos(rad)};
        const float md = static_cast<float>(std::min(rw, rh));
        gs_effect_set_vec2(f->blurFocusDirection, &normal);
        gs_effect_set_float(f->blurFocusWidth, c.focusWidth * md * 0.5f);
        gs_effect_set_float(f->blurFocusFeather, c.focusFeather * md * 0.5f);
        tech = (c.type == BlurType::RadialFocus) ? "GaussianRadialFocus" : "GaussianTiltShift";
    }
    vec2 hdir = {1.0f, 0.0f};
    gs_effect_set_vec2(f->blurDirection, &hdir);
    if (!render_pass(f->ping, src, f->blurEffect, tech, rw, rh, f->targetFormat))
        return nullptr;
    gs_texture_t *mid = gs_texrender_get_texture(f->ping);
    vec2 vdir = {0.0f, 1.0f};
    gs_effect_set_texture(f->blurImage, mid);
    gs_effect_set_vec2(f->blurDirection, &vdir);
    return render_pass(f->pong, mid, f->blurEffect, tech, rw, rh, f->targetFormat)
               ? gs_texrender_get_texture(f->pong)
               : nullptr;
}

gs_texture_t *run_kawase(BlurFilter *f, const FilterSnapshot &c, gs_texture_t *src,
                         uint32_t rw, uint32_t rh, float effRadius)
{
    const BlurKawasePlan *plan = get_cached_kawase(f, effRadius, c.quality, rw, rh);
    if (!plan)
        return nullptr;

    gs_effect_set_int(f->blurEdgeMode, static_cast<int>(c.edgeMode));
    gs_texture_t *cur = src;
    for (int i = 0; i < plan->level_count; ++i) {
        vec2 texel = {1.0f / static_cast<float>(gs_texture_get_width(cur)),
                      1.0f / static_cast<float>(gs_texture_get_height(cur))};
        gs_effect_set_texture(f->blurImage, cur);
        gs_effect_set_vec2(f->blurTexel, &texel);
        gs_effect_set_float(f->blurRadius, 1.0f);
        if (!render_pass(f->levels[i], cur, f->blurEffect, "KawaseDown",
                         plan->widths[i], plan->heights[i], f->targetFormat))
            return nullptr;
        cur = gs_texrender_get_texture(f->levels[i]);
    }

    if (plan->has_residual) {
        gs_texture_t *base = cur;
        const int idx = plan->level_count;
        vec2 dtex = {1.0f / static_cast<float>(gs_texture_get_width(cur)),
                     1.0f / static_cast<float>(gs_texture_get_height(cur))};
        gs_effect_set_texture(f->blurImage, cur);
        gs_effect_set_vec2(f->blurTexel, &dtex);
        gs_effect_set_float(f->blurRadius, 1.0f);
        if (!render_pass(f->levels[idx], cur, f->blurEffect, "KawaseDown",
                         plan->widths[idx], plan->heights[idx], f->targetFormat))
            return nullptr;

        gs_texture_t *deeper = gs_texrender_get_texture(f->levels[idx]);
        vec2 utex = {1.0f / static_cast<float>(gs_texture_get_width(deeper)),
                     1.0f / static_cast<float>(gs_texture_get_height(deeper))};
        const uint32_t bw = std::max(1u, rw / static_cast<uint32_t>(std::max(1, plan->last_divisor)));
        const uint32_t bh = std::max(1u, rh / static_cast<uint32_t>(std::max(1, plan->last_divisor)));
        gs_effect_set_texture(f->blurImage, deeper);
        gs_effect_set_vec2(f->blurTexel, &utex);
        if (!render_pass(f->ping, deeper, f->blurEffect, "KawaseUp", bw, bh, f->targetFormat))
            return nullptr;

        gs_texture_t *resTex = gs_texrender_get_texture(f->ping);
        gs_effect_set_texture(f->blurImage, base);
        gs_effect_set_texture(f->blurSecondImage, resTex);
        gs_effect_set_float(f->blurMixRatio, plan->mix_ratio);
        if (!render_pass(f->pong, base, f->blurEffect, "Mix", bw, bh, f->targetFormat))
            return nullptr;
        cur = gs_texrender_get_texture(f->pong);
    }

    for (int div = plan->last_divisor / 2; div >= 1; div /= 2) {
        gs_texrender_t *&dst = (cur == gs_texrender_get_texture(f->ping)) ? f->pong : f->ping;
        vec2 texel = {1.0f / static_cast<float>(gs_texture_get_width(cur)),
                      1.0f / static_cast<float>(gs_texture_get_height(cur))};
        gs_effect_set_texture(f->blurImage, cur);
        gs_effect_set_vec2(f->blurTexel, &texel);
        const uint32_t uw = std::max(1u, rw / static_cast<uint32_t>(div));
        const uint32_t uh = std::max(1u, rh / static_cast<uint32_t>(div));
        if (!render_pass(dst, cur, f->blurEffect, "KawaseUp", uw, uh, f->targetFormat))
            return nullptr;
        cur = gs_texrender_get_texture(dst);
    }
    return cur;
}

gs_texture_t *run_box(BlurFilter *f, const FilterSnapshot &c, gs_texture_t *src,
                      uint32_t rw, uint32_t rh, float effRadius)
{
    if (!f->boxEffect)
        return nullptr;
    vec2 texel = {1.0f / static_cast<float>(rw), 1.0f / static_cast<float>(rh)};
    vec2 fs = {static_cast<float>(rw), static_cast<float>(rh)};
    vec2 center = {c.centerX, c.centerY};
    const float rad = c.angle * 0.01745329251994329577f;
    vec2 angled = {std::cos(rad), std::sin(rad)};
    vec2 fdir = {-std::sin(rad), std::cos(rad)};
    gs_effect_set_float(f->boxRadius, std::clamp(effRadius, 0.0f, 64.0f));
    gs_effect_set_int(f->boxEdgeMode, static_cast<int>(c.edgeMode));
    gs_effect_set_vec2(f->boxTexel, &texel);
    gs_effect_set_vec2(f->boxFrameSize, &fs);
    gs_effect_set_vec2(f->boxCenter, &center);
    gs_effect_set_float(f->boxFocusWidth, c.focusWidth * std::min(fs.x, fs.y) * 0.5f);
    gs_effect_set_float(f->boxFocusFeather, c.focusFeather * std::min(fs.x, fs.y) * 0.5f);
    gs_effect_set_vec2(f->boxFocusDirection, &fdir);

    gs_texture_t *cur = src;
    const int passes = std::clamp(c.passes, 1, 5);
    for (int i = 0; i < passes; ++i) {
        if (c.type == BlurType::Directional || c.type == BlurType::Zoom) {
            gs_effect_set_texture(f->boxImage, cur);
            if (c.type == BlurType::Directional)
                gs_effect_set_vec2(f->boxDirection, &angled);
            gs_texrender_t *&dst = (cur == gs_texrender_get_texture(f->ping)) ? f->pong : f->ping;
            const char *tech = (c.type == BlurType::Zoom) ? "Zoom" : "Draw";
            if (!render_pass(dst, cur, f->boxEffect, tech, rw, rh, f->targetFormat))
                return nullptr;
            cur = gs_texrender_get_texture(dst);
            continue;
        }
        const char *tech = (c.type == BlurType::TiltShift) ? "TiltShift" : "Draw";
        vec2 hdir = {1.0f, 0.0f};
        gs_effect_set_texture(f->boxImage, cur);
        gs_effect_set_vec2(f->boxDirection, &hdir);
        gs_texrender_t *&hdst = (cur == gs_texrender_get_texture(f->ping)) ? f->pong : f->ping;
        if (!render_pass(hdst, cur, f->boxEffect, tech, rw, rh, f->targetFormat))
            return nullptr;
        cur = gs_texrender_get_texture(hdst);

        vec2 vdir = {0.0f, 1.0f};
        gs_effect_set_texture(f->boxImage, cur);
        gs_effect_set_vec2(f->boxDirection, &vdir);
        gs_texrender_t *&vdst = (cur == gs_texrender_get_texture(f->ping)) ? f->pong : f->ping;
        if (!render_pass(vdst, cur, f->boxEffect, tech, rw, rh, f->targetFormat))
            return nullptr;
        cur = gs_texrender_get_texture(vdst);
    }
    return cur;
}

gs_texture_t *run_tent(BlurFilter *f, const FilterSnapshot &c, gs_texture_t *src,
                       uint32_t rw, uint32_t rh, float effRadius)
{
    if (!f->tentEffect)
        return nullptr;
    vec2 texel = {1.0f / static_cast<float>(rw), 1.0f / static_cast<float>(rh)};
    gs_effect_set_texture(f->tentImage, src);
    gs_effect_set_vec2(f->tentTexel, &texel);
    gs_effect_set_float(f->tentRadius, std::clamp(effRadius, 0.0f, 64.0f));
    gs_effect_set_int(f->tentEdgeMode, static_cast<int>(c.edgeMode));
    if (c.type == BlurType::Directional || c.type == BlurType::Motion) {
        const float rad = c.angle * 0.01745329251994329577f;
        vec2 dir = {std::cos(rad), std::sin(rad)};
        gs_effect_set_vec2(f->tentDirection, &dir);
        const char *tech = (c.type == BlurType::Motion) ? "Motion" : "Draw";
        return render_pass(f->ping, src, f->tentEffect, tech, rw, rh, f->targetFormat)
                   ? gs_texrender_get_texture(f->ping)
                   : nullptr;
    }
    vec2 hdir = {1.0f, 0.0f};
    gs_effect_set_vec2(f->tentDirection, &hdir);
    if (!render_pass(f->ping, src, f->tentEffect, "Draw", rw, rh, f->targetFormat))
        return nullptr;
    gs_texture_t *mid = gs_texrender_get_texture(f->ping);
    vec2 vdir = {0.0f, 1.0f};
    gs_effect_set_texture(f->tentImage, mid);
    gs_effect_set_vec2(f->tentDirection, &vdir);
    return render_pass(f->pong, mid, f->tentEffect, "Draw", rw, rh, f->targetFormat)
               ? gs_texrender_get_texture(f->pong)
               : nullptr;
}

gs_texture_t *run_bilateral(BlurFilter *f, const FilterSnapshot &c, gs_texture_t *src,
                            uint32_t rw, uint32_t rh, float effRadius)
{
    if (!f->bilateralEffect)
        return nullptr;
    const int samples = c.quality <= 0 ? 8 : c.quality == 1 ? 16 : 24;
    vec2 texel = {1.0f / static_cast<float>(rw), 1.0f / static_cast<float>(rh)};
    gs_effect_set_vec2(f->bilateralTexel, &texel);
    gs_effect_set_float(f->bilateralRadius, std::clamp(effRadius, 0.0f, 32.0f));
    gs_effect_set_int(f->bilateralEdgeMode, static_cast<int>(c.edgeMode));
    gs_effect_set_int(f->bilateralSampleCount, samples);
    gs_effect_set_float(f->bilateralEdgeTolerance, std::clamp(c.bilateralTolerance, 0.01f, 1.0f));
    if (c.type == BlurType::Directional) {
        const float rad = c.angle * 0.01745329251994329577f;
        vec2 dir = {std::cos(rad), std::sin(rad)};
        gs_effect_set_texture(f->bilateralImage, src);
        gs_effect_set_vec2(f->bilateralDirection, &dir);
        return render_pass(f->ping, src, f->bilateralEffect, "Draw", rw, rh, f->targetFormat)
                   ? gs_texrender_get_texture(f->ping)
                   : nullptr;
    }
    vec2 hdir = {1.0f, 0.0f};
    gs_effect_set_texture(f->bilateralImage, src);
    gs_effect_set_vec2(f->bilateralDirection, &hdir);
    if (!render_pass(f->ping, src, f->bilateralEffect, "Draw", rw, rh, f->targetFormat))
        return nullptr;
    gs_texture_t *mid = gs_texrender_get_texture(f->ping);
    vec2 vdir = {0.0f, 1.0f};
    gs_effect_set_texture(f->bilateralImage, mid);
    gs_effect_set_vec2(f->bilateralDirection, &vdir);
    return render_pass(f->pong, mid, f->bilateralEffect, "Draw", rw, rh, f->targetFormat)
               ? gs_texrender_get_texture(f->pong)
               : nullptr;
}

gs_texture_t *run_pixelate(BlurFilter *f, const FilterSnapshot &c, gs_texture_t *src)
{
    if (!f->pixelateEffect)
        return nullptr;
    vec2 fs = {static_cast<float>(f->width), static_cast<float>(f->height)};
    const float rad = c.pixelRotation * 0.01745329251994329577f;
    vec2 rot = {std::cos(rad), std::sin(rad)};
    gs_effect_set_texture(f->pixelateImage, src);
    gs_effect_set_float(f->pixelateRadius, std::clamp(c.radius, 2.0f, 256.0f));
    gs_effect_set_vec2(f->pixelateFrameSize, &fs);
    gs_effect_set_int(f->pixelateShape, static_cast<int>(c.pixelShape));
    gs_effect_set_float(f->pixelateSmoothing, std::clamp(c.pixelSmoothing * 0.01f, 0.0f, 0.5f));
    gs_effect_set_vec2(f->pixelateRotation, &rot);
    return render_pass(f->ping, src, f->pixelateEffect, "Draw", f->width, f->height, f->targetFormat)
               ? gs_texrender_get_texture(f->ping)
               : nullptr;
}

gs_texture_t *run_temporal(BlurFilter *f, const FilterSnapshot &c, gs_texture_t *src)
{
    if (!f->temporalEffect || !f->copyEffect)
        return nullptr;
    if (!f->historyValid) {
        gs_effect_set_texture(f->copyImage, src);
        if (!render_pass(f->history, src, f->copyEffect, "Draw", f->width, f->height, f->targetFormat))
            return nullptr;
        f->historyValid = true;
        return gs_texrender_get_texture(f->history);
    }
    gs_texture_t *prev = gs_texrender_get_texture(f->history);
    gs_effect_set_texture(f->temporalCurrent, src);
    gs_effect_set_texture(f->temporalHistory, prev);
    gs_effect_set_float(f->temporalPersistence, std::clamp(c.radius * 0.01f, 0.0f, 0.995f));
    gs_effect_set_float(f->temporalRejection, std::clamp(c.temporalThreshold, 0.0f, 1.0f));
    if (!render_pass(f->ping, src, f->temporalEffect, "Draw", f->width, f->height, f->targetFormat))
        return nullptr;
    gs_texture_t *res = gs_texrender_get_texture(f->ping);
    gs_effect_set_texture(f->copyImage, res);
    if (!render_pass(f->history, res, f->copyEffect, "Draw", f->width, f->height, f->targetFormat))
        return nullptr;
    return gs_texrender_get_texture(f->history);
}

gs_texture_t *run_bokeh(BlurFilter *f, const FilterSnapshot &c, gs_texture_t *src,
                        uint32_t rw, uint32_t rh, float effRadius)
{
    const BlurBokehTapSet *taps = get_cached_bokeh(f, c.quality);
    if (!taps)
        return nullptr;
    vec2 texel = {1.0f / static_cast<float>(rw), 1.0f / static_cast<float>(rh)};
    gs_effect_set_texture(f->blurImage, src);
    gs_effect_set_vec2(f->blurTexel, &texel);
    gs_effect_set_float(f->blurRadius, std::clamp(effRadius, 0.0f, 64.0f));
    gs_effect_set_int(f->blurEdgeMode, static_cast<int>(c.edgeMode));
    gs_effect_set_int(f->blurSampleCount, taps->sample_count);
    gs_effect_set_val(f->blurBokehOffsets, taps->packed_offsets, sizeof(taps->packed_offsets));
    gs_effect_set_int(f->blurApertureBlades, std::clamp(c.apertureBlades, 0, 8));
    gs_effect_set_float(f->blurApertureRotation, c.apertureRotation * 0.01745329251994329577f);
    gs_effect_set_float(f->blurBokehThreshold, std::clamp(c.bokehThreshold, 0.0f, 1.0f));
    gs_effect_set_float(f->blurBokehBoost, std::clamp(c.bokehBoost, 0.0f, 12.0f));
    return render_pass(f->ping, src, f->blurEffect, "Bokeh", rw, rh, f->targetFormat)
               ? gs_texrender_get_texture(f->ping)
               : nullptr;
}

gs_texture_t *run_algorithm(BlurFilter *f, const FilterSnapshot &c, gs_texture_t *src,
                            uint32_t rw, uint32_t rh, float effRadius)
{
    switch (c.algorithm) {
    case Algorithm::Gaussian:
        return run_gaussian(f, c, src, rw, rh, effRadius);
    case Algorithm::DualKawase:
        return run_kawase(f, c, src, rw, rh, effRadius);
    case Algorithm::Box:
        return run_box(f, c, src, rw, rh, effRadius);
    case Algorithm::Pixelate:
        return run_pixelate(f, c, src);
    case Algorithm::Temporal:
        return run_temporal(f, c, src);
    case Algorithm::Tent:
        return run_tent(f, c, src, rw, rh, effRadius);
    case Algorithm::Bilateral:
        return run_bilateral(f, c, src, rw, rh, effRadius);
    case Algorithm::Bokeh:
        return run_bokeh(f, c, src, rw, rh, effRadius);
    }
    return nullptr;
}

int compute_preview_mode(const FilterSnapshot &c)
{
    if (!c.previewOverlay)
        return 0;
    if (c.mask.isActive())
        return 1;
    const bool isTilt = (c.algorithm == Algorithm::Gaussian || c.algorithm == Algorithm::Box) &&
                        c.type == BlurType::TiltShift;
    if (isTilt)
        return 2;
    const bool isRadial = c.algorithm == Algorithm::Gaussian && c.type == BlurType::RadialFocus;
    if (isRadial)
        return 3;
    return 0;
}

void draw_output(BlurFilter *f, gs_texture_t *tex)
{
    if (!tex)
        tex = gs_texrender_get_texture(f->input);
    if (!tex || !f->copyEffect) {
        obs_source_skip_video_filter(f->source);
        return;
    }
    gs_effect_set_texture(f->copyImage, tex);
    while (gs_effect_loop(f->copyEffect, "Draw"))
        gs_draw_sprite(tex, 0, f->width, f->height);
}

void blur_render(void *data, gs_effect_t *)
{
    auto *f = static_cast<BlurFilter *>(data);
    FilterSnapshot c;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        c = f->pending;
    }

    const bool bgActive = c.bgActive();
    const bool hasRadius = c.radius > 0.001f;
    if (f->width == 0 || f->height == 0 || !f->blurEffect || !f->copyEffect ||
        (!hasRadius && !c.glass.enabled && !bgActive && !c.previewOverlay) ||
        (c.mix <= 0.001f && !c.previewOverlay)) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    // True HDR / 10-bit precision when upstream source is extended / scRGB.
    const enum gs_color_space cs = blur_get_color_space(f, 0, nullptr);
    const enum gs_color_format desiredFmt =
        (cs == GS_CS_709_EXTENDED || cs == GS_CS_709_SCRGB) ? GS_RGBA16F : GS_RGBA;
    if (desiredFmt != f->targetFormat) {
        destroy_all_targets(f);
        f->targetFormat = desiredFmt;
    }

    if (c.algorithm != f->lastAlgorithm) {
        f->historyValid = false;
        f->lastAlgorithm = c.algorithm;
    }

    const int div = algo_supports_scaling(c.algorithm) ? scale_divisor(c.processingScale) : 1;
    const bool useScale = hasRadius && div > 1;
    reclaim_unused_targets(f, c, useScale);
    sync_mask_image_on_gfx(f, c);

    if (!capture_input(f))
        return;
    gs_texture_t *inputTex = gs_texrender_get_texture(f->input);
    gs_texture_t *workTex = inputTex;
    gs_texture_t *fgBackup = inputTex;

    // Background source handling (eliminates dark cutout halos or keeps subject sharp over blurred bg).
    gs_texture_t *bgTex = nullptr;
    if (bgActive) {
        bgTex = render_external_source(f, f->bgRender, c.bgSourceName);
        if (bgTex && c.bgMode == BackgroundMode::CompositeBehind) {
            gs_effect_set_texture(f->copyImage, inputTex);
            gs_effect_set_texture(f->copyBg, bgTex);
            if (render_pass(f->merged, inputTex, f->copyEffect, "PreComposite", f->width, f->height,
                            f->targetFormat)) {
                workTex = gs_texrender_get_texture(f->merged);
                fgBackup = workTex;
            }
        } else if (bgTex && c.bgMode == BackgroundMode::BlurBgOnly) {
            workTex = bgTex;
        }
    }

    // Optional Half / Quarter resolution processing for 4x-16x speedup on heavy Bokeh/Bilateral/Gaussian.
    gs_texture_t *blurred = workTex;
    if (hasRadius) {
        uint32_t procW = f->width;
        uint32_t procH = f->height;
        float effRadius = c.radius;
        gs_texture_t *algoInput = workTex;

        if (useScale) {
            procW = std::max(1u, f->width / static_cast<uint32_t>(div));
            procH = std::max(1u, f->height / static_cast<uint32_t>(div));
            effRadius = c.radius / static_cast<float>(div);
            gs_effect_set_texture(f->copyImage, workTex);
            if (render_pass(f->downscale, workTex, f->copyEffect, "Draw", procW, procH,
                            f->targetFormat)) {
                algoInput = gs_texrender_get_texture(f->downscale);
            } else {
                procW = f->width;
                procH = f->height;
                effRadius = c.radius;
            }
        }

        gs_texture_t *res = run_algorithm(f, c, algoInput, procW, procH, effRadius);
        if (!res) {
            draw_output(f, inputTex);
            return;
        }
        blurred = res;
    }

    // In BlurBgOnly mode, place crisp original foreground over the blurred background.
    if (bgTex && c.bgMode == BackgroundMode::BlurBgOnly) {
        gs_effect_set_texture(f->copyImage, inputTex);
        gs_effect_set_texture(f->copyBg, blurred);
        if (render_pass(f->merged, inputTex, f->copyEffect, "PreComposite", f->width, f->height,
                        f->targetFormat)) {
            blurred = gs_texrender_get_texture(f->merged);
        }
    }

    const int previewMode = compute_preview_mode(c);
    const bool needsComposite = c.mask.isActive() || c.glass.enabled || c.mix < 0.999f ||
                                c.blendMode != BlendMode::Normal || previewMode != 0;

    // Draw unified composite pass DIRECTLY to OBS output (eliminates extra full-res RT & blit pass!).
    if (needsComposite && f->compositeEffect) {
        gs_texture_t *maskTex = nullptr;
        if (c.mask.isActive()) {
            if (c.mask.type == MaskType::Image)
                maskTex = f->maskImageLoaded ? f->maskImageFile.texture : nullptr;
            else if (c.mask.type == MaskType::Source)
                maskTex = render_external_source(f, f->maskRender, c.mask.sourceName);
        }

        FilterSnapshot effective = c;
        if (c.mask.needsMaskTexture() && !maskTex)
            effective.mask.enabled = false;

        gs_effect_set_texture(f->compositeParams.image, blurred);
        gs_effect_set_texture(f->compositeParams.originalImage, fgBackup);
        if (maskTex)
            gs_effect_set_texture(f->compositeParams.maskImage, maskTex);
        applyCompositeParams(f->compositeParams, effective, previewMode, f->width, f->height);
        while (gs_effect_loop(f->compositeEffect, "Draw"))
            gs_draw_sprite(blurred, 0, f->width, f->height);
        return;
    }

    draw_output(f, blurred);
}

} // namespace

void register_plexus_blur_filter()
{
    static obs_source_info info{};
    info.id = kSourceId;
    info.type = OBS_SOURCE_TYPE_FILTER;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return obs_module_text("PlexusBlur.Name"); };
    info.create = blur_create;
    info.destroy = blur_destroy;
    info.update = blur_update;
    info.get_defaults = blur_defaults;
    info.get_properties = blur_properties;
    info.video_tick = blur_tick;
    info.video_render = blur_render;
    info.video_get_color_space = blur_get_color_space;
    obs_register_source(&info);
}
