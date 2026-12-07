#include "im_vf_internal.h"

static bool im_vf_subscriber_due(im_vf_subscriber_t *sub, uint64_t now_us)
{
    uint32_t interval_us;

    if (sub->cfg.target_fps == 0) {
        return true;
    }

    interval_us = 1000000U / sub->cfg.target_fps;
    if (sub->last_delivery_us == 0 ||
        now_us - sub->last_delivery_us >= interval_us) {
        return true;
    }

    return false;
}

static int im_vf_deliver_latest_copy(im_vf_subscriber_t *sub,
                                     const im_vf_frame_t *frame)
{
    uint32_t bytes = frame->image.data_size;
    int ret;

    if (bytes == 0) {
        bytes = im_vf_img_calc_size(frame->image.format, frame->image.width, frame->image.height,
                                      frame->image.stride[0]);
    }

    if (bytes == 0) {
        IM_LOGE("im_vf subscriber: empty payload");
        return IM_VF_ERR_INVALID_ARG;
    }

    if (sub->latest_buf_size < bytes) {
        if (sub->latest_buf != NULL) {
            im_vf_free(sub->latest_buf);
            sub->latest_buf = NULL;
            sub->latest_buf_size = 0;
        }
        sub->latest_buf = (uint8_t *)im_vf_memalign(IM_VF_CFG_POOL_ALIGN, bytes);
        if (sub->latest_buf == NULL) {
            IM_LOGE("im_vf subscriber: latest buffer alloc failed name=%.*s bytes=%u",
                    (int)sizeof(sub->cfg.name), sub->cfg.name, (unsigned)bytes);
            return IM_VF_ERR_NO_MEMORY;
        }
        sub->latest_buf_size = bytes;
    }

    ret = im_vf_img_copy_payload(&frame->image, sub->latest_buf, sub->latest_buf_size);
    if (ret < 0) {
        IM_LOGE("im_vf subscriber: payload copy failed ret=%d", ret);
        return ret;
    }

    sub->latest_frame = *frame;
    sub->latest_frame.owner_ops = NULL;
    sub->latest_frame.owner = NULL;
    sub->latest_frame.priv = NULL;
    sub->latest_frame.ref_cnt = 1;
    sub->latest_frame.image.vaddr[0] = sub->latest_buf;
    sub->latest_frame.image.vaddr[1] = NULL;
    sub->latest_frame.image.vaddr[2] = NULL;
    if (frame->image.format == IM_VF_FMT_NV12 || frame->image.format == IM_VF_FMT_NV21) {
        sub->latest_frame.image.vaddr[1] = sub->latest_buf +
                                     sub->latest_frame.image.stride[0] *
                                     sub->latest_frame.image.height;
    }

    ret = sub->cfg.frame_cb(&sub->latest_frame, sub->cfg.user_data);
    if (ret != IM_VF_OK)
        IM_LOGE("im_vf subscriber: callback failed ret=%d", ret);
    return ret;
}

static int im_vf_deliver_to_subscriber(im_vf_subscriber_t *sub,
                                       im_vf_frame_t *frame)
{
    int ret;

    switch (sub->cfg.delivery) {
    case IM_VF_DELIVERY_REF_SHORT:
        ret = im_vf_frame_retain(frame);
        if (ret != IM_VF_OK) {
            return ret;
        }
        ret = sub->cfg.frame_cb(frame, sub->cfg.user_data);
        if (ret != IM_VF_OK)
            IM_LOGE("im_vf subscriber: callback failed ret=%d", ret);
        im_vf_frame_release(frame);
        return ret;
    case IM_VF_DELIVERY_SDK_COPY_LATEST:
        return im_vf_deliver_latest_copy(sub, frame);
    case IM_VF_DELIVERY_APP_COPY:
    default:
        ret = sub->cfg.frame_cb(frame, sub->cfg.user_data);
        if (ret != IM_VF_OK)
            IM_LOGE("im_vf subscriber: callback failed ret=%d", ret);
        return ret;
    }
}

int im_vf_graph_publish(im_vf_graph_t *graph, im_vf_frame_t *frame)
{
    uint8_t i;
    im_vf_subscriber_t *targets[IM_VF_CFG_MAX_SUBSCRIBERS];
    uint8_t target_count = 0;

    if (graph == NULL || frame == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&graph->lock);
    for (i = 0; i < IM_VF_CFG_MAX_SUBSCRIBERS; i++) {
        if (!graph->subscribers[i].active) {
            continue;
        }
        if (graph->subscribers[i].cfg.stream_id != frame->stream_id ||
            graph->subscribers[i].cfg.frame_type != frame->frame_type) {
            continue;
        }
        if (!im_vf_subscriber_due(&graph->subscribers[i], frame->image.timestamp)) {
            continue;
        }
        graph->subscribers[i].last_delivery_us = frame->image.timestamp;
        targets[target_count++] = &graph->subscribers[i];
    }
    os_mutex_unlock(&graph->lock);

    for (i = 0; i < target_count; i++) {
        im_vf_deliver_to_subscriber(targets[i], frame);
    }

    return IM_VF_OK;
}

int im_vf_subscribe(im_vf_graph_t *graph, const im_vf_subscribe_cfg_t *cfg,
                    im_vf_subscriber_t **out_sub)
{
    uint8_t i;

    if (graph == NULL || cfg == NULL || cfg->frame_cb == NULL ||
        im_vf_graph_find_stream_by_id(graph, cfg->stream_id) == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&graph->lock);
    for (i = 0; i < IM_VF_CFG_MAX_SUBSCRIBERS; i++) {
        if (!graph->subscribers[i].active) {
            memset(&graph->subscribers[i], 0, sizeof(graph->subscribers[i]));
            memcpy(&graph->subscribers[i].cfg, cfg, sizeof(*cfg));
            graph->subscribers[i].active = true;
            if (out_sub != NULL) {
                *out_sub = &graph->subscribers[i];
            }
            os_mutex_unlock(&graph->lock);
            return IM_VF_OK;
        }
    }
    os_mutex_unlock(&graph->lock);

    return IM_VF_ERR_NO_MEMORY;
}

int im_vf_unsubscribe(im_vf_graph_t *graph, im_vf_subscriber_t *sub)
{
    if (graph == NULL || sub == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&graph->lock);
    sub->active = false;
    if (sub->latest_buf != NULL) {
        im_vf_free(sub->latest_buf);
    }
    memset(sub, 0, sizeof(*sub));
    os_mutex_unlock(&graph->lock);

    return IM_VF_OK;
}
