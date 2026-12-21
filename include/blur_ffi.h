#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BLUR_MAX_GAUSSIAN_PAIRS 128
#define BLUR_MAX_BOKEH_TAPS 64
#define BLUR_MAX_KAWASE_LEVELS 9

typedef struct BlurGaussianKernel {
    float center_weight;
    int32_t pair_count;
    float offsets[BLUR_MAX_GAUSSIAN_PAIRS];
    float weights[BLUR_MAX_GAUSSIAN_PAIRS];
} BlurGaussianKernel;

typedef struct BlurBokehTapSet {
    int32_t sample_count;
    float packed_offsets[BLUR_MAX_BOKEH_TAPS * 2];
} BlurBokehTapSet;

typedef struct BlurKawasePlan {
    int32_t level_count;
    int32_t last_divisor;
    bool has_residual;
    int32_t residual_divisor;
    float mix_ratio;
    uint32_t widths[BLUR_MAX_KAWASE_LEVELS];
    uint32_t heights[BLUR_MAX_KAWASE_LEVELS];
} BlurKawasePlan;

typedef struct BlurPreset {
    uint32_t id;
    int32_t algorithm;
    int32_t blur_type;
    float radius;
    int32_t quality;
    int32_t passes;
    int32_t pixel_shape;
    int32_t aperture_blades;
    float bokeh_threshold;
    float bokeh_boost;
    float temporal_threshold;
    float focus_width;
    float focus_feather;
    int32_t mask_type;
    float mask_width;
    float mask_height;
    float mask_corner_radius;
    float mask_feather;
    bool glass_enabled;
    uint32_t glass_tint_argb;
    float glass_tint_opacity;
    float glass_grain;
    float glass_border_width;
    float glass_border_opacity;
    float glass_sheen;
    float mix;
    int32_t blend_mode;
    int32_t processing_scale;
    int32_t edge_mode;
    float glass_prism;
} BlurPreset;

bool blur_build_gaussian_kernel(float sigma, int32_t quality, BlurGaussianKernel *out);
bool blur_build_bokeh_taps(int32_t quality, BlurBokehTapSet *out);
bool blur_plan_dual_kawase(float radius, int32_t quality, uint32_t width, uint32_t height,
                           BlurKawasePlan *out);
uint32_t blur_preset_count(void);
bool blur_get_preset(uint32_t id, BlurPreset *out);

#ifdef __cplusplus
}
#endif
