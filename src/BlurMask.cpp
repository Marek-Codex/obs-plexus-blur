#include "BlurMask.hpp"

#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <algorithm>

namespace plexus::blur {
namespace {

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

bool maskTypeChanged(obs_properties_t *props, obs_property_t *, obs_data_t *settings)
{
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
    maskType = gs_effect_get_param_by_name(effect, "mask_type");
    maskChannel = gs_effect_get_param_by_name(effect, "mask_channel");
    maskInvert = gs_effect_get_param_by_name(effect, "mask_invert");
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
}

void addMaskDefaults(obs_data_t *settings)
{
    obs_data_set_default_int(settings, kMaskType, static_cast<int>(MaskType::None));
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
    obs_property_list_add_int(type, obs_module_text("Mask.Type.None"), static_cast<int>(MaskType::None));
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Crop"), static_cast<int>(MaskType::Crop));
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Rectangle"), static_cast<int>(MaskType::Rectangle));
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Circle"), static_cast<int>(MaskType::Circle));
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Source"), static_cast<int>(MaskType::Source));
    obs_property_list_add_int(type, obs_module_text("Mask.Type.Image"), static_cast<int>(MaskType::Image));
    obs_property_set_modified_callback(type, maskTypeChanged);

    obs_properties_add_float_slider(group, kMaskCropLeft, obs_module_text("Mask.Crop.Left"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskCropRight, obs_module_text("Mask.Crop.Right"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskCropTop, obs_module_text("Mask.Crop.Top"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskCropBottom, obs_module_text("Mask.Crop.Bottom"), 0.0, 100.0, 0.1);

    obs_properties_add_float_slider(group, kMaskCenterX, obs_module_text("Mask.CenterX"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskCenterY, obs_module_text("Mask.CenterY"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskWidth, obs_module_text("Mask.Width"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskHeight, obs_module_text("Mask.Height"), 0.0, 100.0, 0.1);
    obs_properties_add_float_slider(group, kMaskCorner, obs_module_text("Mask.CornerRadius"), 0.0, 50.0, 0.1);

    obs_property_t *source = obs_properties_add_list(group, kMaskSource, obs_module_text("Mask.Source"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    addVideoSourceListEntries(source);

    obs_properties_add_path(group, kMaskImage, obs_module_text("Mask.Image"), OBS_PATH_FILE,
                            "Images (*.png *.jpg *.jpeg *.bmp *.tga *.webp);;All files (*.*)", nullptr);

    obs_property_t *channel = obs_properties_add_list(group, kMaskChannel, obs_module_text("Mask.Channel"),
                                                      OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(channel, obs_module_text("Mask.Channel.Alpha"), static_cast<int>(MaskChannel::Alpha));
    obs_property_list_add_int(channel, obs_module_text("Mask.Channel.Luminance"), static_cast<int>(MaskChannel::Luminance));

    obs_properties_add_float_slider(group, kMaskFeather, obs_module_text("Mask.Feather"), 0.0, 50.0, 0.1);
    obs_properties_add_bool(group, kMaskInvert, obs_module_text("Mask.Invert"));

    obs_properties_add_group(props, "mask_group", obs_module_text("Mask.Group"), OBS_GROUP_NORMAL, group);
}

void updateMaskVisibility(obs_properties_t *props, obs_data_t *settings)
{
    obs_properties_t *group = props;
    if (obs_property_t *gp = obs_properties_get(props, "mask_group"))
        group = obs_property_group_content(gp);
    if (!group)
        return;

    const auto type = static_cast<MaskType>(obs_data_get_int(settings, kMaskType));
    const bool crop = type == MaskType::Crop;
    const bool shape = type == MaskType::Rectangle || type == MaskType::Circle;
    const bool textured = type == MaskType::Source || type == MaskType::Image;
    const bool any = type != MaskType::None;

    auto setVis = [group](const char *name, bool vis) {
        if (obs_property_t *p = obs_properties_get(group, name))
            obs_property_set_visible(p, vis);
    };
    setVis(kMaskCropLeft, crop);
    setVis(kMaskCropRight, crop);
    setVis(kMaskCropTop, crop);
    setVis(kMaskCropBottom, crop);
    setVis(kMaskCenterX, shape);
    setVis(kMaskCenterY, shape);
    setVis(kMaskWidth, shape);
    setVis(kMaskHeight, shape);
    setVis(kMaskCorner, type == MaskType::Rectangle);
    setVis(kMaskSource, type == MaskType::Source);
    setVis(kMaskImage, type == MaskType::Image);
    setVis(kMaskChannel, textured);
    setVis(kMaskFeather, crop || shape);
    setVis(kMaskInvert, any);
}

MaskSettings readMaskSettings(obs_data_t *settings)
{
    MaskSettings m;
    m.type = static_cast<MaskType>(obs_data_get_int(settings, kMaskType));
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
        m.type = MaskType::None;
    if (m.type == MaskType::Image && m.imagePath.empty())
        m.type = MaskType::None;
    return m;
}

void applyCompositeParams(const CompositeParams &params, const MaskSettings &mask,
                          const GlassSettings &glass, uint32_t width, uint32_t height)
{
    const float fw = static_cast<float>(width);
    const float fh = static_cast<float>(height);

    gs_effect_set_int(params.maskType, static_cast<int>(mask.type));
    gs_effect_set_int(params.maskChannel, static_cast<int>(mask.channel));
    gs_effect_set_int(params.maskInvert, mask.invert ? 1 : 0);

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
}

} // namespace plexus::blur
