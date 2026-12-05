#include "im_af_cap_common.h"

int im_af_cap_set_volume(uint32_t volume)
{
    im_af_cap_session_t *cap = im_af_cap_session_get();
    int backend_ret;

    if (cap == NULL || volume > IM_AF_VOLUME_MAX_PERCENT) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&cap->lock);
    cap->volume = volume;
    backend_ret = im_af_cap_backend_set_volume(cap->backend, volume);
    cap->hw_volume_enabled =
        im_af_cap_backend_hw_volume_enabled(cap->backend);
    os_mutex_unlock(&cap->lock);
    if (backend_ret != IM_AF_OK && backend_ret != IM_AF_ERR_UNSUPPORTED) {
        return backend_ret;
    }
    return IM_AF_OK;
}

int im_af_cap_get_volume(uint32_t *volume)
{
    im_af_cap_session_t *cap = im_af_cap_session_get();

    if (cap == NULL || volume == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&cap->lock);
    *volume = cap->volume;
    os_mutex_unlock(&cap->lock);
    return IM_AF_OK;
}

int im_af_cap_set_mute(bool mute)
{
    im_af_cap_session_t *cap = im_af_cap_session_get();
    int backend_ret;

    if (cap == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&cap->lock);
    cap->muted = mute;
    os_mutex_unlock(&cap->lock);
    backend_ret = im_af_cap_backend_set_mute(cap->backend, mute);
    os_mutex_lock(&cap->lock);
    cap->hw_mute_enabled =
        im_af_cap_backend_hw_mute_enabled(cap->backend);
    os_mutex_unlock(&cap->lock);
    if (backend_ret != IM_AF_OK && backend_ret != IM_AF_ERR_UNSUPPORTED) {
        return backend_ret;
    }
    return IM_AF_OK;
}
