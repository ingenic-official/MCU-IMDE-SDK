#include "im_af_player_common.h"

int im_af_player_set_volume(uint32_t volume)
{
    unsigned int i;
    int ret = IM_AF_OK;
    im_af_player_context_t *context = im_af_player_context_get();
    uint32_t hardware_volume;

    if (context == NULL || volume > IM_AF_VOLUME_MAX_PERCENT) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (!context->initialized) {
        return IM_AF_ERR_BAD_STATE;
    }
    os_mutex_lock(&context->lock);
    context->output_volume = volume;
    hardware_volume = volume > 100u ? 100u : volume;
    for (i = 0u; i < IM_AF_PLAYER_MAX_TASKS; ++i) {
        im_af_player_task_t *task = &context->tasks[i];

        if (task->in_use && !task->task_cfg.mix.enable_mix) {
            if (task->backend == NULL) {
                task->hw_volume_enabled = false;
                continue;
            }
            int backend_ret = im_af_player_backend_set_volume(task->backend,
                                                               hardware_volume);
            if (backend_ret == IM_AF_OK) {
                task->hw_volume_enabled = volume <= 100u;
            } else if (backend_ret == IM_AF_ERR_UNSUPPORTED ||
                       backend_ret == IM_AF_ERR_BAD_STATE) {
                task->hw_volume_enabled = false;
            }
            if (ret == IM_AF_OK && backend_ret != IM_AF_OK &&
                backend_ret != IM_AF_ERR_UNSUPPORTED &&
                backend_ret != IM_AF_ERR_BAD_STATE) {
                ret = backend_ret;
            }
        }
    }
    os_mutex_unlock(&context->lock);
    return ret;
}

int im_af_player_set_mute(bool mute)
{
    unsigned int i;
    int ret = IM_AF_OK;
    im_af_player_context_t *context = im_af_player_context_get();

    if (context == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (!context->initialized) {
        return IM_AF_ERR_BAD_STATE;
    }
    os_mutex_lock(&context->lock);
    context->output_muted = mute;
    for (i = 0u; i < IM_AF_PLAYER_MAX_TASKS; ++i) {
        im_af_player_task_t *task = &context->tasks[i];

        if (task->in_use && !task->task_cfg.mix.enable_mix) {
            if (task->backend == NULL) {
                task->hw_mute_enabled = false;
                continue;
            }
            int backend_ret = im_af_player_backend_set_mute(task->backend, mute);
            if (backend_ret == IM_AF_OK) {
                task->hw_mute_enabled = true;
            } else if (backend_ret == IM_AF_ERR_UNSUPPORTED ||
                       backend_ret == IM_AF_ERR_BAD_STATE) {
                task->hw_mute_enabled = false;
            }
            if (ret == IM_AF_OK && backend_ret != IM_AF_OK &&
                backend_ret != IM_AF_ERR_UNSUPPORTED &&
                backend_ret != IM_AF_ERR_BAD_STATE) {
                ret = backend_ret;
            }
        }
    }
    os_mutex_unlock(&context->lock);
    return ret;
}
