#include "BlurMask.hpp"

#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <algorithm>
#include <cmath>

namespace plexus::blur {
namespace {

constexpr const char *kMaskEnabled = "mask_enabled";
constexpr const char *kMaskType = "mask_type";
constexpr const char *kMaskChannel = "mask_channel";
constexpr const char *kMaskInvert = "mask_invert";
constexpr const char *kMaskCropLeft = "mask_crop_left";
constexpr const char *kMaskCropRight = "mask_crop_right";
constexpr const char *kMaskCropTop = "mask_crop_top";
constexpr const char *kMaskCropBottom = "mask_crop_bottom";
constexpr const char *kMaskCenterX = "mask_center_x";
constexpr const char *kMaskCenterY = "mask_center_y";
constexpr const char *kMaskWidth = "mask_width";
constexpr const char *kMaskHeight = "mask_height";
constexpr const char *kMaskCorner = "mask_corner_radius";
constexpr const char *kMaskFeather = "mask_feather";
constexpr const char *kMaskSource = "mask_source";
constexpr const char *kMaskImage = "mask_image";

bool maskEnabledOrTypeChanged(obs_properties_t *props, obs_property_t *, obs_data_t *settings)
{
    if (obs_data_get_bool(settings, kMaskEnabled) &&
        static_cast<MaskType>(obs_data_get_int(settings, kMaskType)) == MaskType::None) {
        obs_data_set_int(settings, kMaskType, static_cast<int>(MaskType::Rectangle));
    }
    updateMaskVisibility(props, settings);
    return true;
}

bool addSourceEntry(void *data, obs_source_t *source)
{
    auto *list = static_cast<obs_property_t *>(data);
    if (!source || (obs_source_get_output_flags(source) & OBS_SOURCE_VIDEO) == 0)
        return true;
    const char *name = obs_source_get_name(source);
    if (name && *name)
        obs_property_list_add_string(list, name, name);
    return true;
}

} // namespace

void addVideoSourceListEntries(obs_property_t *list)
{
    obs_property_list_add_string(list, "", "");
    obs_enum_sources(addSourceEntry, list);
    obs_enum_scenes(addSourceEntry, list);
}

void CompositeParams::resolve(gs_effect_t *effect)
{
    if (!effect)
        return;
    image = gs_effect_get_param_by_name(effect, "image");
    originalImage = gs_effect_get_param_by_name(effect, "original_image");
    maskImage = gs_effect_get_param_by_name(effect, "mask_image");
    maskEnabled = gs_effect_get_param_by_name(effect, "mask_enabled");
    maskType = gs_effect_get_param_by_name(effect, "mask_type");
    maskChannel = gs_effect_get_param_by_name(effect, "mask_channel");
    maskInvert = gs_effect_get_param_by_name(effect, "mask_invert");
    mixAmount = gs_effect_get_param_by_name(effect, "mix_amount");
    blendMode = gs_effect_get_param_by_name(effect, "blend_mode");
    frameSize = gs_effect_get_param_by_name(effect, "frame_size");
    cropInset = gs_effect_get_param_by_name(effect, "crop_inset");
    shapeCenter = gs_effect_get_param_by_name(effect, "shape_center");
    shapeHalfSize = gs_effect_get_param_by_name(effect, "shape_half_size");
    cornerRadius = gs_effect_get_param_by_name(effect, "corner_radius");
    feather = gs_effect_get_param_by_name(effect, "feather");
    glassEnabled = gs_effect_get_param_by_name(effect, "glass_enabled");
    glassTint = gs_effect_get_param_by_name(effect, "glass_tint");
    glassGrain = gs_effect_get_param_by_name(effect, "glass_grain");
    glassBorderW = gs_effect_get_param_by_name(effect, "glass_border_w");
    glassBorderA = gs_effect_get_param_by_name(effect, "glass_border_a");
    glassSheen = gs_effect_get_param_by_name(effect, "glass_sheen");
    glassPrism = gs_effect_get_param_by_name(effect, "glass_prism");
    previewOverlay = gs_effect_get_param_by_name(effect, "preview_overlay");
    focusCenter = gs_effect_get_param_by_name(effect, "focus_center");
    focusWidth = gs_effect_get_param_by_name(effect, "focus_width");
    focusFeather = gs_effect_get_param_by_name(effect, "focus_feather");
    focusDirection = gs_effect_get_param_by_name(effect, "focus_direction");
}

void addMaskDefaults(obs_data_t *settings)
{
    obs_data_set_default_bool(settings, kMaskEnabled, false);
    obs_data_set_default_int(settings, kMaskType, static_cast<int>(MaskType::Rectangle));
    obs_data_set_default_int(settings, kMaskChannel, static_cast<int>(MaskChannel::Alpha));
    obs_data_set_default_bool(settings, kMaskInvert, false);
    obs_data_set_default_double(settings, kMaskCropLeft, 0.0);
    obs_data_set_default_double(settings, kMaskCropRight, 0.0);
    obs_data_set_default_double(settings, kMaskCropTop, 0.0);
    obs_data_set_default_double(settings, kMaskCropBottom, 0.0);
    obs_data_set_default_double(settings, kMaskCenterX, 50.0);
    obs_data_set_default_double(settings, kMaskCenterY, 50.0);
    obs_data_set_default_double(settings, kMaskWidth, 40.0);
    obs_data_set_default_double(settings, kMaskHeight, 40.0);
    obs_data_set_default_double(settings, kMaskCorner, 0.0);
    obs_data_set_default_double(settings, kMaskFeather, 2.0);
}

void addMaskProperties(obs_properties_t *props)
{
    obs_properties_t *group = obs_properties_create();
    obs_property_t *type = obs_properties_add_list(group, kMaskType, obs_module_text("Mask.Type"),
                                                   OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Crop"),
                              static_cast<int>(MaskType::Crop));
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Rectangle"),
                              static_cast<int>(MaskType::Rectangle));
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Circle"),
                              static_cast<int>(MaskType::Circle));
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Source"),
                              static_cast<int>(MaskType::Source));
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Image"),
                              static_cast<int>(MaskType::Image));
    obs_property_set_modified_callback(type, maskEnabledOrTypeChanged);

    obs_properties_add_float_slider(group, kMaskCropLeft, obs_module_text("Mask.Crop.Left"), 0.0,
                                    100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskCropRight, obs_module_text("Mask.Crop.Right"), 0.0,
                                    100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskCropTop, obs_module_text("Mask.Crop.Top"), 0.0,
                                    100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskCropBottom, obs_module_text("Mask.Crop.Bottom"),
                                    0.0, 100.0, 0.1);

    obs_properties_add_float_slider(group, kMaskCenterX, obs_module_text("Mask.CenterX"), 0.0,
                                    100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskCenterY, obs_module_text("Mask.CenterY"), 0.0,
                                    100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskWidth, obs_module_text("Mask.Width"), 0.0, 100.0,
                                    0.1);
    obs_properties_add_float_slider(group, kMaskHeight, obs_module_text("Mask.Height"), 0.0, 100.0,
                                    0.1);
    obs_properties_add_float_slider(group, kMaskCorner, obs_module_text("Mask.CornerRadius"), 0.0,
                                    50.0, 0.1);

    obs_property_t *source = obs_properties_add_list(group, kMaskSource,
                                                     obs_module_text("Mask.Source"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    addVideoSourceListEntries(source);

    obs_properties_add_path(group, kMaskImage, obs_module_text("Mask.Image"), OBS_PATH_FILE,
                            "Images (*.png *.jpg *.jpeg *.bmp *.tga *.webp);;All files (*.*)",
                            nullptr);

    obs_property_t *channel = obs_properties_add_list(group, kMaskChannel,
                                                      obs_module_text("Mask.Channel"),
                                                      OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(channel, obs_module_text("Mask.Channel.Alpha"),
                              static_cast<int>(MaskChannel::Alpha));
    obs_property_list_add_int(channel, obs_module_text("Mask.Channel.Luminance"),
                              static_cast<int>(MaskChannel::Luminance));

    obs_properties_add_float_slider(group, kMaskFeather, obs_module_text("Mask.Feather"), 0.0,
                                    50.0, 0.1);
    obs_properties_add_bool(group, kMaskInvert, obs_module_text("Mask.Invert"));

    obs_property_t *gp = obs_properties_add_group(props, kMaskEnabled,
                                                  obs_module_text("Mask.Group"),
                                                  OBS_GROUP_CHECKABLE, group);
    obs_property_set_modified_callback(gp, maskEnabledOrTypeChanged);
}

void updateMaskVisibility(obs_properties_t *props, obs_data_t *settings)
{
    obs_properties_t *group = props;
    if (obs_property_t *gp = obs_properties_get(props, kMaskEnabled))
        group = obs_property_group_content(gp);
    if (!group)
        return;

    // Infer enabled for legacy v1.0.0 configs that didn't store mask_enabled.
    const auto rawType = static_cast<MaskType>(obs_data_get_int(settings, kMaskType));
    const bool enabled = obs_data_has_user_value(settings, kMaskEnabled)
                             ? obs_data_get_bool(settings, kMaskEnabled)
                             : (rawType != MaskType::None);
    const MaskType type = (rawType == MaskType::None) ? MaskType::Rectangle : rawType;

    const bool crop = enabled && type == MaskType::Crop;
    const bool shape = enabled && (type == MaskType::Rectangle || type == MaskType::Circle);
    const bool textured = enabled && (type == MaskType::Source || type == MaskType::Image);

    auto setVis = [group](const char *name, bool vis) {
        if (obs_property_t *p = obs_properties_get(group, name))
            obs_property_set_visible(p, vis);
    };
    setVis(kMaskType, enabled);
    setVis(kMaskCropLeft, crop);
    setVis(kMaskCropRight, crop);
    setVis(kMaskCropTop, crop);
    setVis(kMaskCropBottom, crop);
    setVis(kMaskCenterX, shape);
    setVis(kMaskCenterY, shape);
    setVis(kMaskWidth, shape);
    setVis(kMaskHeight, shape);
    setVis(kMaskCorner, enabled && type == MaskType::Rectangle);
    setVis(kMaskSource, enabled && type == MaskType::Source);
    setVis(kMaskImage, enabled && type == MaskType::Image);
    setVis(kMaskChannel, textured);
    setVis(kMaskFeather, crop || shape);
    setVis(kMaskInvert, enabled);
}

MaskSettings readMaskSettings(obs_data_t *settings)
{
    MaskSettings m;
    m.type = static_cast<MaskType>(obs_data_get_int(settings, kMaskType));
    if (obs_data_has_user_value(settings, kMaskEnabled))
        m.enabled = obs_data_get_bool(settings, kMaskEnabled);
    else
        m.enabled = (m.type != MaskType::None);
    if (m.type == MaskType::None)
        m.enabled = false;

    m.channel = static_cast<MaskChannel>(obs_data_get_int(settings, kMaskChannel));
    m.invert = obs_data_get_bool(settings, kMaskInvert);
    m.cropLeft = static_cast<float>(obs_data_get_double(settings, kMaskCropLeft));
    m.cropRight = static_cast<float>(obs_data_get_double(settings, kMaskCropRight));
    m.cropTop = static_cast<float>(obs_data_get_double(settings, kMaskCropTop));
    m.cropBottom = static_cast<float>(obs_data_get_double(settings, kMaskCropBottom));
    m.centerX = static_cast<float>(obs_data_get_double(settings, kMaskCenterX));
    m.centerY = static_cast<float>(obs_data_get_double(settings, kMaskCenterY));
    m.width = static_cast<float>(obs_data_get_double(settings, kMaskWidth));
    m.height = static_cast<float>(obs_data_get_double(settings, kMaskHeight));
    m.cornerRadius = static_cast<float>(obs_data_get_double(settings, kMaskCorner));
    m.feather = static_cast<float>(obs_data_get_double(settings, kMaskFeather));
    const char *src = obs_data_get_string(settings, kMaskSource);
    m.sourceName = src ? src : "";
    const char *img = obs_data_get_string(settings, kMaskImage);
    m.imagePath = img ? img : "";
    if (m.type == MaskType::Source && m.sourceName.empty())
        m.enabled = false;
    if (m.type == MaskType::Image && m.imagePath.empty())
        m.enabled = false;
    return m;
}

void applyCompositeParams(const CompositeParams &params, const FilterSnapshot &cfg,
                          int previewOverlayMode, uint32_t width, uint32_t height)
{
    const float fw = static_cast<float>(width);
    const float fh = static_cast<float>(height);
    const MaskSettings &mask = cfg.mask;
    const GlassSettings &glass = cfg.glass;

    gs_effect_set_int(params.maskEnabled, mask.isActive() ? 1 : 0);
    gs_effect_set_int(params.maskType, static_cast<int>(mask.type));
    gs_effect_set_int(params.maskChannel, static_cast<int>(mask.channel));
    gs_effect_set_int(params.maskInvert, mask.invert ? 1 : 0);

    gs_effect_set_float(params.mixAmount, std::clamp(cfg.mix, 0.0f, 1.0f));
    gs_effect_set_int(params.blendMode, static_cast<int>(cfg.blendMode));

    vec2 frameSize = {fw, fh};
    gs_effect_set_vec2(params.frameSize, &frameSize);

    vec4 crop = {mask.cropLeft * 0.01f * fw, mask.cropRight * 0.01f * fw,
                 mask.cropTop * 0.01f * fh, mask.cropBottom * 0.01f * fh};
    gs_effect_set_vec4(params.cropInset, &crop);

    vec2 center = {mask.centerX * 0.01f * fw, mask.centerY * 0.01f * fh};
    gs_effect_set_vec2(params.shapeCenter, &center);

    vec2 halfSize = {mask.width * 0.01f * fw * 0.5f, mask.height * 0.01f * fh * 0.5f};
    gs_effect_set_vec2(params.shapeHalfSize, &halfSize);

    const float shorter = std::min(halfSize.x, halfSize.y);
    gs_effect_set_float(params.cornerRadius, mask.cornerRadius * 0.01f * shorter);
    gs_effect_set_float(params.feather, mask.feather * 0.01f * std::min(fw, fh));

    // Frosted Glass / Acrylic (OBS color is ABGR).
    const float r = static_cast<float>(glass.tintColorObs & 0xFF) / 255.0f;
    const float g = static_cast<float>((glass.tintColorObs >> 8) & 0xFF) / 255.0f;
    const float b = static_cast<float>((glass.tintColorObs >> 16) & 0xFF) / 255.0f;
    vec4 tint = {r, g, b, std::clamp(glass.tintOpacity * 0.01f, 0.0f, 1.0f)};
    gs_effect_set_int(params.glassEnabled, glass.enabled ? 1 : 0);
    gs_effect_set_vec4(params.glassTint, &tint);
    gs_effect_set_float(params.glassGrain, std::clamp(glass.grain * 0.01f, 0.0f, 1.0f));
    gs_effect_set_float(params.glassBorderW, std::clamp(glass.borderWidth, 0.0f, 12.0f));
    gs_effect_set_float(params.glassBorderA, std::clamp(glass.borderOpacity * 0.01f, 0.0f, 1.0f));
    gs_effect_set_float(params.glassSheen, std::clamp(glass.sheen * 0.01f, 0.0f, 1.0f));
    gs_effect_set_float(params.glassPrism, std::clamp(glass.prism * 0.01f, 0.0f, 1.0f));

    // Visual Mask / Focus Overlay params
    const float md = std::min(fw, fh);
    const float rad = cfg.angle * 0.01745329251994329577f;
    vec2 fcenter = {cfg.centerX, cfg.centerY};
    vec2 fdir = {-std::sin(rad), std::cos(rad)};
    gs_effect_set_int(params.previewOverlay, previewOverlayMode);
    gs_effect_set_vec2(params.focusCenter, &fcenter);
    gs_effect_set_float(params.focusWidth, cfg.focusWidth * md * 0.5f);
    gs_effect_set_float(params.focusFeather, cfg.focusFeather * md * 0.5f);
    gs_effect_set_vec2(params.focusDirection, &fdir);
}

} // namespace plexus::blur
