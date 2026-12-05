#include "im_vf_display_internal.h"

bool im_vf_display_cfg_has_external(const im_vf_display_cfg_t *cfg)
{
    uint8_t i;

    if (cfg == NULL) {
        return false;
    }

    for (i = 0; i < cfg->layer_count && i < IM_VF_CFG_MAX_LAYERS; i++) {
        if (cfg->layers[i].enable &&
            im_vf_display_layer_is_external(&cfg->layers[i])) {
            return true;
        }
    }

    return false;
}

bool im_vf_display_uses_ipu_backend(const im_vf_display_cfg_t *cfg)
{
    im_vf_display_mode_t mode;

    return im_vf_display_resolve_mode(cfg, &mode) == IM_VF_OK &&
        mode == IM_VF_DISPLAY_MODE_IPU_FB_SINGLE;
}

int im_vf_display_resolve_mode(const im_vf_display_cfg_t *cfg,
                               im_vf_display_mode_t *mode)
{
    bool external;

    if (cfg == NULL || mode == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (cfg->backend < IM_VF_DISPLAY_BACKEND_AUTO ||
        cfg->backend > IM_VF_DISPLAY_BACKEND_IPU_LCD) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (cfg->backend == IM_VF_DISPLAY_BACKEND_IPU_LCD ||
        cfg->mode == IM_VF_DISPLAY_MODE_IPU_DPU ||
        cfg->mode == IM_VF_DISPLAY_MODE_IPU_FB_CONTINUOUS) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    external = im_vf_display_cfg_has_external(cfg);
    *mode = cfg->mode;
    if (*mode == IM_VF_DISPLAY_MODE_AUTO) {
        *mode = external || cfg->backend == IM_VF_DISPLAY_BACKEND_IPU_FB ?
            IM_VF_DISPLAY_MODE_IPU_FB_SINGLE : IM_VF_DISPLAY_MODE_FB;
    }
    if ((*mode == IM_VF_DISPLAY_MODE_FB &&
         (external || cfg->backend == IM_VF_DISPLAY_BACKEND_IPU_FB)) ||
        (*mode == IM_VF_DISPLAY_MODE_IPU_FB_SINGLE &&
         cfg->backend == IM_VF_DISPLAY_BACKEND_FB)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (*mode != IM_VF_DISPLAY_MODE_FB &&
        *mode != IM_VF_DISPLAY_MODE_IPU_FB_SINGLE) {
        return IM_VF_ERR_INVALID_ARG;
    }
#ifndef CONFIG_IMVF_ENABLE_IPU
    if (*mode == IM_VF_DISPLAY_MODE_IPU_FB_SINGLE) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
#endif
    return IM_VF_OK;
}

static int im_vf_display_check_layer_source(const im_vf_display_cfg_t *cfg,
                                            const im_vf_display_layer_cfg_t *layer)
{
    const im_vf_display_layer_provider_t *provider;
    uint8_t stream_id;
    im_vf_frame_type_t frame_type;
    int ret = IM_VF_ERR_INVALID_ARG;

    switch (layer->source.type) {
    case IM_VF_DISPLAY_SOURCE_STREAM:
    case IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM:
        ret = im_vf_display_resolve_stream(cfg, layer, &stream_id, &frame_type);
        break;
    case IM_VF_DISPLAY_SOURCE_IMAGE:
        ret = im_vf_image_validate(&layer->source.image);
        break;
    case IM_VF_DISPLAY_SOURCE_PROVIDER:
        provider = layer->source.provider.instance;
        if (provider && provider->acquire &&
            (provider->release || provider->release_checked)) {
            ret = (layer->source.provider.policy == IM_VF_BUFFER_BORROW ||
                   layer->source.provider.policy == IM_VF_BUFFER_COPY_ON_UPDATE) ?
                IM_VF_OK : IM_VF_ERR_NOT_SUPPORTED;
        }
        break;
    default:
        break;
    }
    if (ret != IM_VF_OK) {
        IM_LOGE("[IM_VF_DISP] invalid source display=%u layer=%u type=%d ret=%d",
                cfg->display_id, layer->layer_id, layer->source.type, ret);
    }
    return ret;
}

int im_vf_display_validate_config(const im_vf_display_cfg_t *cfg)
{
    im_vf_display_mode_t mode;
    uint8_t i;
    uint8_t j;
    uint8_t active = 0U;
    int ret;

    if (cfg == NULL || cfg->layer_count == 0U ||
        cfg->layer_count > IM_VF_CFG_MAX_LAYERS ||
        cfg->display_id >= IM_VF_CFG_MAX_DISPLAYS || cfg->device_id != 0U) {
        return IM_VF_ERR_INVALID_ARG;
    }
    ret = im_vf_display_resolve_mode(cfg, &mode);
    if (ret != IM_VF_OK) {
        return ret;
    }
    for (i = 0U; i < cfg->layer_count; i++) {
        const im_vf_display_layer_cfg_t *layer = &cfg->layers[i];

        for (j = 0U; j < i; j++) {
            if (layer->layer_id == cfg->layers[j].layer_id) {
                return IM_VF_ERR_INVALID_ARG;
            }
        }
        if (layer->enable) {
            active++;
            ret = im_vf_display_check_layer_source(cfg, layer);
            if (ret != IM_VF_OK) {
                return ret;
            }
            if (layer->src_rect.w < 0 || layer->src_rect.h < 0 ||
                layer->dst_rect.w < 0 || layer->dst_rect.h < 0 ||
                (layer->src_rect.w == 0) != (layer->src_rect.h == 0) ||
                (layer->dst_rect.w == 0) != (layer->dst_rect.h == 0)) {
                return IM_VF_ERR_INVALID_ARG;
            }
        }
    }
    if (active == 0U || active > 2U ||
        (mode == IM_VF_DISPLAY_MODE_FB && active != 1U)) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    return IM_VF_OK;
}
