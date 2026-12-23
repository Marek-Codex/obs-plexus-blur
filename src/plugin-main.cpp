#include "BlurFilter.hpp"
#include <obs-module.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-plexus-blur", "en-US")

EXPORT const char *obs_module_name(void)
{
    return "OBS Plexus Blur";
}

EXPORT const char *obs_module_description(void)
{
    return "GPU-accelerated blur, cinema bokeh, pixelate, masking, background compositing, and frosted-glass filter for OBS Studio.";
}

EXPORT const char *obs_module_author(void)
{
    return "Marek (Plexus Forge)";
}

bool obs_module_load(void)
{
    register_plexus_blur_filter();
    blog(LOG_INFO, "[obs-plexus-blur] Loaded Plexus Blur v1.1.1");
    return true;
}

void obs_module_unload(void)
{
}
