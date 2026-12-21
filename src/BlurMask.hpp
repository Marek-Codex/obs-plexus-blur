#pragma once

#include "BlurConfig.hpp"
#include <graphics/graphics.h>
#include <obs-module.h>

namespace plexus::blur {

struct CompositeParams {
    gs_eparam_t *image = nullptr;
    gs_eparam_t *originalImage = nullptr;
    gs_eparam_t *maskImage = nullptr;
    gs_eparam_t *maskEnabled = nullptr;
    gs_eparam_t *maskType = nullptr;
    gs_eparam_t *maskChannel = nullptr;
    gs_eparam_t *maskInvert = nullptr;
    gs_eparam_t *mixAmount = nullptr;
    gs_eparam_t *blendMode = nullptr;
    gs_eparam_t *frameSize = nullptr;
    gs_eparam_t *cropInset = nullptr;
    gs_eparam_t *shapeCenter = nullptr;
    gs_eparam_t *shapeHalfSize = nullptr;
    gs_eparam_t *cornerRadius = nullptr;
    gs_eparam_t *feather = nullptr;
    gs_eparam_t *glassEnabled = nullptr;
    gs_eparam_t *glassTint = nullptr;
    gs_eparam_t *glassGrain = nullptr;
    gs_eparam_t *glassBorderW = nullptr;
    gs_eparam_t *glassBorderA = nullptr;
    gs_eparam_t *glassSheen = nullptr;
    gs_eparam_t *glassPrism = nullptr;
    gs_eparam_t *previewOverlay = nullptr;
    gs_eparam_t *focusCenter = nullptr;
    gs_eparam_t *focusWidth = nullptr;
    gs_eparam_t *focusFeather = nullptr;
    gs_eparam_t *focusDirection = nullptr;

    void resolve(gs_effect_t *effect);
};

void addVideoSourceListEntries(obs_property_t *list);
void addMaskDefaults(obs_data_t *settings);
void addMaskProperties(obs_properties_t *props);
MaskSettings readMaskSettings(obs_data_t *settings);
void updateMaskVisibility(obs_properties_t *props, obs_data_t *settings);
void applyCompositeParams(const CompositeParams &params, const FilterSnapshot &cfg,
                          int previewOverlayMode, uint32_t width, uint32_t height);

} // namespace plexus::blur
