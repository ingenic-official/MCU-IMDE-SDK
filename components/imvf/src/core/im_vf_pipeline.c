#include "im_vf_internal.h"
#include "i2d/im_vf_i2d_internal.h"
#include "scaler/im_vf_scaler_internal.h"

static uint32_t g_logged_raw_mask;

static const im_vf_stream_cfg_t *im_vf_pipeline_find_stream_by_camera(
    const im_vf_graph_t *graph, uint8_t camera_id)
{
    uint8_t i;

    for (i = 0; i < graph->cfg.stream_count && i < IM_VF_CFG_MAX_STREAMS; i++) {
        const im_vf_stream_cfg_t *stream = &graph->cfg.streams[i];

        if (stream->camera.enable && stream->camera.camera_id == camera_id) {
            return stream;
        }
    }
    return NULL;
}

static bool im_vf_pipeline_needs_i2d(const im_vf_stream_cfg_t *stream)
{
    return stream != NULL && stream->i2d.enable;
}

static bool im_vf_pipeline_needs_scaler(const im_vf_stream_cfg_t *stream)
{
    return stream != NULL && stream->scaler.enable;
}

static int im_vf_pipeline_ensure_i2d_pool(im_vf_graph_t *graph,
                                          const im_vf_frame_t *src,
                                          const im_vf_i2d_process_params_t *params,
                                          im_vf_pool_t **out_pool)
{
    im_vf_frame_spec_t spec;
    im_vf_pool_t *pool = NULL;
    uint8_t depth;
    uint8_t i;
    int ret;

    if (graph == NULL || src == NULL || params == NULL || out_pool == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    *out_pool = NULL;

    ret = im_vf_i2d_calc_output_spec(&src->image, params, &spec);
    if (ret != IM_VF_OK) {
        return ret;
    }

    /* Pools are shared by output layout, not by camera or stream id. */
    os_mutex_lock(&graph->lock);
    for (i = 0; i < IM_VF_ARRAY_SIZE(graph->i2d_pool_group.pools); i++) {
        im_vf_pool_t *candidate = &graph->i2d_pool_group.pools[i];

        if (candidate->initialized && candidate->width == spec.width &&
            candidate->height == spec.height && candidate->format == spec.format &&
            candidate->stride0 == spec.stride0) {
            pool = candidate;
            break;
        }
    }

    if (pool == NULL) {
        for (i = 0; i < IM_VF_ARRAY_SIZE(graph->i2d_pool_group.pools); i++) {
            if (!graph->i2d_pool_group.pools[i].initialized) {
                pool = &graph->i2d_pool_group.pools[i];
                break;
            }
        }
        if (pool != NULL) {
            depth = graph->cfg.i2d_pool_depth ? graph->cfg.i2d_pool_depth :
                    IM_VF_CFG_I2D_POOL_DEPTH;
            if (im_vf_pool_init(pool, "i2d", depth, spec.data_size,
                                spec.width, spec.height, spec.stride0,
                                spec.format, spec.frame_type) != IM_VF_OK) {
                pool = NULL;
            }
        }
    }
    os_mutex_unlock(&graph->lock);

    if (pool == NULL) {
        return IM_VF_ERR_NO_MEMORY;
    }
    *out_pool = pool;
    return IM_VF_OK;
}

static int im_vf_pipeline_ensure_scaler_pool(im_vf_graph_t *graph,
                                             const im_vf_frame_t *src,
                                             const im_vf_scaler_cfg_t *cfg,
                                             im_vf_pool_t **out_pool)
{
    im_vf_frame_spec_t spec;
    im_vf_pool_t *pool = NULL;
    uint8_t depth;
    uint8_t i;
    int ret;

    if (graph == NULL || src == NULL || cfg == NULL || out_pool == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    *out_pool = NULL;

    ret = im_vf_scaler_calc_output_spec(&src->image, cfg, &spec);
    if (ret != IM_VF_OK) {
        return ret;
    }

    os_mutex_lock(&graph->lock);
    for (i = 0; i < IM_VF_ARRAY_SIZE(graph->scaler_pool_group.pools); i++) {
        im_vf_pool_t *candidate = &graph->scaler_pool_group.pools[i];

        if (candidate->initialized && candidate->width == spec.width &&
            candidate->height == spec.height && candidate->format == spec.format &&
            candidate->stride0 == spec.stride0) {
            pool = candidate;
            break;
        }
    }
    if (pool == NULL) {
        for (i = 0; i < IM_VF_ARRAY_SIZE(graph->scaler_pool_group.pools); i++) {
            if (!graph->scaler_pool_group.pools[i].initialized) {
                pool = &graph->scaler_pool_group.pools[i];
                break;
            }
        }
        if (pool != NULL) {
            depth = graph->cfg.scaler_pool_depth ? graph->cfg.scaler_pool_depth :
                    IM_VF_CFG_SCALER_POOL_DEPTH;
            if (im_vf_pool_init(pool, "scaler", depth, spec.data_size,
                                spec.width, spec.height, spec.stride0,
                                spec.format, spec.frame_type) != IM_VF_OK) {
                pool = NULL;
            }
        }
    }
    os_mutex_unlock(&graph->lock);

    if (pool == NULL) {
        return IM_VF_ERR_NO_MEMORY;
    }
    *out_pool = pool;
    return IM_VF_OK;
}

static int process_input(im_vf_graph_t *g, const im_vf_stream_cfg_t *stream,
    im_vf_frame_t *raw)
{
    im_vf_frame_t *i2d = NULL;
    im_vf_frame_t *scaled = NULL;
    im_vf_frame_t *src;
    im_vf_pool_t *pool;
    im_vf_i2d_process_params_t params;
    uint8_t si;
    uint32_t bit;
    int ret = IM_VF_OK;
    int first = IM_VF_OK;
    for (si = 0; si < g->cfg.stream_count; si++)
        if (&g->cfg.streams[si] == stream)
            break;
    if (si >= 32)
        return IM_VF_ERR_INVALID_ARG;
    bit = 1UL << si;
    os_enter_critical();
    if (g->processing_mask & bit) {
        os_exit_critical();
        return IM_VF_ERR_BUSY;
    }
    g->processing_mask |= bit;
    os_exit_critical();
    ret = im_vf_image_validate(&raw->image);
    if (ret != IM_VF_OK)
        goto out;
    if (raw->frame_type != IM_VF_FRAME_INPUT || !raw->owner_ops ||
        !raw->owner_ops->retain || !raw->owner_ops->release) {
        ret = IM_VF_ERR_INVALID_ARG;
        IM_LOGE("im_vf pipeline: invalid input stream=%u ret=%d", raw->stream_id, ret);
        goto out;
    }
    if (!(g_logged_raw_mask & bit)) {
        g_logged_raw_mask |= bit;
        IM_LOGI("[IM_VF] stream%u %s %ux%u stride%u bytes%u",
                raw->stream_id, im_vf_format_name(raw->image.format),
                (unsigned)raw->image.width, (unsigned)raw->image.height,
                (unsigned)raw->image.stride[0], (unsigned)raw->image.data_size);
    }
    if (stream->camera.enable && raw->camera_id < IM_VF_CFG_MAX_CAMERAS &&
        im_vf_debug_should_capture(raw->camera_id, IM_VF_FRAME_INPUT))
        im_vf_debug_save_frame(raw, "raw");
    first = im_vf_graph_publish(g, raw);
    if (im_vf_pipeline_needs_i2d(stream)) {
        params.rotation = stream->i2d.rotation;
        params.dst_format = stream->i2d.dst_format;
        ret = im_vf_pipeline_ensure_i2d_pool(g, raw, &params, &pool);
        if (ret != IM_VF_OK) {
            IM_LOGE("im_vf pipeline: I2D pool prepare failed ret=%d", ret);
            goto out;
        }
        ret = im_vf_pool_acquire_timeout(pool, stream->stream_id, raw->camera_id,
            raw->image.frame_id, raw->image.timestamp, IM_VF_CFG_I2D_POOL_WAIT_MS, &i2d);
        if (ret != IM_VF_OK) {
            IM_LOGE("im_vf pipeline: I2D pool acquire failed stream=%u ret=%d",
                    raw->stream_id, ret);
            goto out;
        }
        ret = im_vf_i2d_process(&raw->image, &i2d->image, &params);
        if (ret != IM_VF_OK) {
            IM_LOGE("im_vf pipeline: I2D process failed stream=%u ret=%d", raw->stream_id, ret);
            goto out;
        }
        if (stream->camera.enable && raw->camera_id < IM_VF_CFG_MAX_CAMERAS &&
            im_vf_debug_should_capture(raw->camera_id, IM_VF_FRAME_I2D))
            im_vf_debug_save_frame(i2d, "i2d");
        ret = im_vf_graph_publish(g, i2d);
        if (first == IM_VF_OK)
            first = ret;
    }
    if (im_vf_pipeline_needs_scaler(stream)) {
        src = stream->scaler.input_type == IM_VF_FRAME_I2D ? i2d : raw;
        ret = im_vf_pipeline_ensure_scaler_pool(g, src, &stream->scaler, &pool);
        if (ret != IM_VF_OK) {
            IM_LOGE("im_vf pipeline: scaler pool prepare failed ret=%d", ret);
            goto out;
        }
        ret = im_vf_pool_acquire(pool, stream->stream_id, raw->camera_id,
            raw->image.frame_id, raw->image.timestamp, &scaled);
        if (ret != IM_VF_OK) {
            if (ret != IM_VF_ERR_BUSY) {
                IM_LOGE("im_vf pipeline: scaler pool acquire failed stream=%u ret=%d",
                        raw->stream_id, ret);
            }
            goto out;
        }
        ret = im_vf_scaler_process(&src->image, &scaled->image);
        if (ret != IM_VF_OK) {
            IM_LOGE("im_vf pipeline: scaler process failed stream=%u ret=%d", raw->stream_id, ret);
            goto out;
        }
        if (stream->camera.enable && raw->camera_id < IM_VF_CFG_MAX_CAMERAS &&
            im_vf_debug_should_capture(raw->camera_id, IM_VF_FRAME_SCALED))
            im_vf_debug_save_frame(scaled, "scaled");
        ret = im_vf_graph_publish(g, scaled);
        if (first == IM_VF_OK)
            first = ret;
    }
    ret = im_vf_graph_handle_display(g, raw, i2d, scaled);
    if (ret == IM_VF_OK)
        ret = first;
out:
    if (scaled)
        im_vf_frame_release(scaled);
    if (i2d)
        im_vf_frame_release(i2d);
    os_enter_critical();
    g->processing_mask &= ~bit;
    os_exit_critical();
    return ret;
}

int im_vf_graph_submit_frame(im_vf_graph_t *g, im_vf_frame_t *input)
{
    const im_vf_stream_cfg_t *stream;
    int ret;
    if (!input || input->magic != IM_VF_FRAME_MAGIC)
        return IM_VF_ERR_INVALID_ARG;
    ret = im_vf_graph_enter(g);
    if (ret != IM_VF_OK)
        return ret;
    stream = im_vf_graph_find_stream_by_id(g, input->stream_id);
    if (!g->running)
        ret = IM_VF_ERR_BAD_STATE;
    else if (!stream)
        ret = IM_VF_ERR_NOT_FOUND;
    else if (stream->camera.enable)
        ret = IM_VF_ERR_BAD_STATE;
    else ret = process_input(g, stream, input);
    im_vf_graph_leave(g);
    return ret;
}

int im_vf_push_camera_frame(im_vf_graph_t *g, im_vf_frame_t *input)
{
    const im_vf_stream_cfg_t *stream;
    int ret;
    if (!input || input->magic != IM_VF_FRAME_MAGIC)
        return IM_VF_ERR_INVALID_ARG;
    ret = im_vf_graph_enter(g);
    if (ret != IM_VF_OK)
        return ret;
    stream = im_vf_pipeline_find_stream_by_camera(g, input->camera_id);
    if (!g->running)
        ret = IM_VF_ERR_BAD_STATE;
    else if (!stream)
        ret = IM_VF_ERR_NOT_FOUND;
    else {
        /* Camera adapter owns this descriptor until its first publication. */
        input->stream_id = stream->stream_id;
        ret = process_input(g, stream, input);
        /* Camera processing errors have no synchronous application caller.
         * Format is the only cause of NOT_SUPPORTED; size and stride are logged at INFO. */
        if (ret == IM_VF_ERR_NOT_SUPPORTED) {
            IM_LOGE("[IM_VF] camera%u %s unsupported",
                    (unsigned int)input->camera_id, im_vf_format_name(input->image.format));
        }
    }
    im_vf_graph_leave(g);
    return ret;
}
