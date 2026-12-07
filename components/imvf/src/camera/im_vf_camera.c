#include "im_vf_internal.h"
#include "camera/im_vf_camera_backend.h"

#include <os/thread.h>
#include <im_time.h>

static uint8_t g_logged_camera_thread_enter_mask;
static uint8_t g_logged_camera_first_frame_mask;

#define IM_VF_CAMERA_FRAME_WAIT_MS 3000U
#define IM_VF_CAMERA_STOP_WAIT_MS  5000U
#define IM_VF_CAMERA_STOP_POLL_MS  5U
#define IM_VF_CAMERA_BUSY_RETRY_MS 1U

static int im_vf_camera_frame_release(im_vf_frame_t *frame)
{
    im_vf_camera_runtime_t *rt;

    if (frame == NULL || frame->owner == NULL || frame->priv == NULL) {
        IM_LOGE("im_vf camera: release invalid frame");
        return IM_VF_ERR_INVALID_ARG;
    }

    rt = (im_vf_camera_runtime_t *)frame->owner;
    os_mutex_lock(&rt->lock);
    if (frame->ref_cnt <= 0) {
        os_mutex_unlock(&rt->lock);
        IM_LOGE("im_vf camera: release invalid ref");
        return IM_VF_ERR_BAD_STATE;
    }
    frame->ref_cnt--;
    if (frame->ref_cnt == 0) {
        if (rt->camera_dev != NULL && rt->backend_ops != NULL &&
            rt->backend_ops->put_frame != NULL) {
            if (rt->backend_ops->put_frame(rt->camera_dev, frame->priv) != IM_VF_OK) {
                /* Keep the descriptor occupied with ref=0 for cleanup retry. */
                os_mutex_unlock(&rt->lock);
                return IM_VF_ERR_DRIVER;
            }
        }
        frame->priv = NULL;
        for (uint8_t i = 0; i < IM_VF_CFG_CAMERA_DESC_DEPTH; i++) {
            if (&rt->raw_desc[i] == frame) {
                rt->raw_desc_in_use[i] = 0;
                break;
            }
        }
    }
    os_mutex_unlock(&rt->lock);

    return IM_VF_OK;
}

static int im_vf_camera_frame_retain(im_vf_frame_t *frame)
{
    im_vf_camera_runtime_t *rt;

    if (frame == NULL || frame->owner == NULL) {
        IM_LOGE("im_vf camera: retain invalid frame");
        return IM_VF_ERR_INVALID_ARG;
    }

    rt = (im_vf_camera_runtime_t *)frame->owner;
    os_mutex_lock(&rt->lock);
    if (frame->ref_cnt <= 0) {
        os_mutex_unlock(&rt->lock);
        IM_LOGE("im_vf camera: retain invalid ref");
        return IM_VF_ERR_BAD_STATE;
    }
    frame->ref_cnt++;
    os_mutex_unlock(&rt->lock);

    return IM_VF_OK;
}

static const im_vf_frame_owner_ops_t g_camera_owner_ops = {
    .retain = im_vf_camera_frame_retain,
    .release = im_vf_camera_frame_release,
};

static im_vf_frame_t *im_vf_camera_acquire_raw_desc(im_vf_camera_runtime_t *rt)
{
    uint8_t n;
    im_vf_frame_t *frame = NULL;

    if (rt == NULL) {
        return NULL;
    }

    os_mutex_lock(&rt->lock);
    for (n = 0; n < IM_VF_CFG_CAMERA_DESC_DEPTH; n++) {
        uint8_t idx = (rt->raw_desc_next_idx + n) % IM_VF_CFG_CAMERA_DESC_DEPTH;

        if (!rt->raw_desc_in_use[idx] && rt->raw_desc[idx].ref_cnt == 0) {
            rt->raw_desc_in_use[idx] = 1;
            rt->raw_desc_next_idx = (idx + 1U) % IM_VF_CFG_CAMERA_DESC_DEPTH;
            frame = &rt->raw_desc[idx];
            im_vf_frame_init(frame);
            break;
        }
    }
    os_mutex_unlock(&rt->lock);

    return frame;
}

static im_vf_camera_wait_error_t im_vf_camera_wait_usable_frame(
    im_vf_camera_runtime_t *rt, camera_frame_info_t *frame_out)
{
    uint64_t deadline_us = sys_time_get_us() +
                           (uint64_t)IM_VF_CAMERA_FRAME_WAIT_MS * 1000U;

    while (rt->running) {
        uint64_t now_us = sys_time_get_us();
        uint32_t remaining_ms;
        error_code_t status;
        im_vf_camera_wait_error_t wait_error;

        if (now_us >= deadline_us) {
            return IM_VF_CAMERA_WAIT_TIMEOUT;
        }
        remaining_ms = (uint32_t)((deadline_us - now_us + 999U) / 1000U);
        status = rt->backend_ops->wait_frame(rt->camera_dev, frame_out,
                                            remaining_ms);
        if (status == IM_OK) {
            /* The caller must return this frame even if stop was requested. */
            return IM_VF_CAMERA_WAIT_OK;
        }
        if (!rt->running) {
            break;
        }

        switch (status) {
        case IM_ERR_TIMEOUT:
            return IM_VF_CAMERA_WAIT_TIMEOUT;

        case IM_ERR_BUSY:
            os_msleep(IM_VF_CAMERA_BUSY_RETRY_MS);
            deadline_us = sys_time_get_us() +
                          (uint64_t)IM_VF_CAMERA_FRAME_WAIT_MS * 1000U;
            break;

        case IM_ERR_NOT_READY:
            wait_error = rt->backend_ops->get_frame_error(rt->camera_dev);
            if (wait_error != IM_VF_CAMERA_WAIT_OK) {
                return wait_error;
            }
            /* Retry empty wakeups within the original deadline. */
            os_msleep(1U);
            break;

        default:
            IM_LOGE("[IM_VF_CAM] camera[%u] wait failed status=%d",
                    (unsigned int)rt->camera_id, (int)status);
            return IM_VF_CAMERA_WAIT_DRIVER_ERROR;
        }
    }
    return IM_VF_CAMERA_WAIT_STREAM_OFF;
}

static void im_vf_camera_thread(void *arg)
{
    im_vf_camera_runtime_t *rt = (im_vf_camera_runtime_t *)arg;
    uint8_t log_bit;
    uint8_t retry_count = 0;

    if (rt == NULL || rt->camera_dev == NULL || rt->backend_ops == NULL ||
        rt->camera_info.pixel_format == IM_VF_FMT_INVALID) {
        if (rt != NULL) {
            rt->thread_exited = true;
        }
        return;
    }

    log_bit = (uint8_t)(1U << rt->camera_id);

    if ((g_logged_camera_thread_enter_mask & log_bit) == 0U) {
        g_logged_camera_thread_enter_mask |= log_bit;
        IM_LOGD("[IM_VF_CAM] thread enter cam=%u\n",
                (unsigned int)rt->camera_id);
    }

    while (rt->running) {
        camera_frame_info_t frame_info;
        im_vf_camera_wait_error_t err;
        im_vf_frame_t *raw;
        void *buf;

        err = im_vf_camera_wait_usable_frame(rt, &frame_info);
        if (err != IM_VF_CAMERA_WAIT_OK) {
            if (!rt->running) {
                break;
            }

            IM_LOGE("im_vf camera: get frame failed cam=%u status=%d", rt->camera_id, err);

            if (retry_count++ >= 1) {
                break;
            }

            bool held = false;
            os_mutex_lock(&rt->lock);
            for (uint8_t n = 0; n < IM_VF_CFG_CAMERA_DESC_DEPTH; n++)
                if (rt->raw_desc_in_use[n])
                    held = true;
            os_mutex_unlock(&rt->lock);
            if (held)
                break;
            if (rt->backend_ops->recover != NULL) {
                rt->backend_ops->recover(rt->camera_dev, err);
            }
            continue;
        }

        buf = frame_info.vaddr;
        retry_count = 0;
        if (!rt->running) {
            rt->backend_ops->put_frame(rt->camera_dev, buf);
            break;
        }

        if ((g_logged_camera_first_frame_mask & log_bit) == 0U) {
            g_logged_camera_first_frame_mask |= log_bit;
            IM_LOGD("[IM_VF_CAM] first frame cam=%u frame=%u timestamp_us=%llu buf=%p\n",
                    (unsigned int)rt->camera_id,
                    (unsigned int)frame_info.sequence,
                    (unsigned long long)frame_info.timestamp_us, buf);
        }

        raw = im_vf_camera_acquire_raw_desc(rt);
        if (raw == NULL) {
            rt->backend_ops->put_frame(rt->camera_dev, buf);
            continue;
        }

        raw->image.frame_id = frame_info.sequence;
        raw->image.timestamp = frame_info.timestamp_us;
        raw->camera_id = rt->camera_id;
        raw->frame_type = IM_VF_FRAME_CAM_RAW;
        raw->image.format = rt->camera_info.pixel_format;
        raw->image.width = rt->camera_info.width;
        raw->image.height = rt->camera_info.height;
        raw->image.stride[0] = rt->camera_info.line_length;
        raw->image.vaddr[0] = buf;
        /* frame_info.size is the aligned capacity, not the image payload. */
        raw->image.data_size = rt->camera_info.frame_size;
        if (raw->image.format == IM_VF_FMT_NV12 ||
            raw->image.format == IM_VF_FMT_NV21) {
            raw->image.stride[1] = rt->camera_info.line_length;
            raw->image.vaddr[1] = (uint8_t *)buf +
                            rt->camera_info.uv_data_offset;
        }
        raw->owner = rt;
        raw->owner_ops = &g_camera_owner_ops;
        raw->priv = buf;

        im_vf_push_camera_frame(rt->graph, raw);
        im_vf_frame_release(raw);
    }

    rt->running = false;
    /* Graph quiesces consumers before any backend queue reset. */
    rt->thread_exited = true;
}

int im_vf_camera_open(im_vf_graph_t *graph, const im_vf_camera_cfg_t *cfg)
{
    im_vf_camera_runtime_t *rt;
    const im_vf_camera_backend_ops_t *ops;
    void *camera = NULL;
    im_vf_camera_info_t info;
    int ret;

    if (graph == NULL || cfg == NULL || cfg->camera_id >= IM_VF_CFG_MAX_CAMERAS) {
        return IM_VF_ERR_INVALID_ARG;
    }

    rt = &graph->cameras[cfg->camera_id];
    if (rt->opened) {
        return IM_VF_OK;
    }

    ops = im_vf_camera_backend_get_ops();
    ret = ops->open(cfg->camera_id, cfg, &camera, &info);
    if (ret != IM_VF_OK) {
        return ret;
    }

    rt->camera_id = cfg->camera_id;
    os_mutex_init(&rt->lock);
    rt->camera_dev = camera;
    rt->backend_ops = ops;
    rt->camera_info = info;
    rt->graph = graph;
    rt->opened = true;
    rt->running = false;
    rt->thread_exited = true;

    return IM_VF_OK;
}

int im_vf_camera_start_all(im_vf_graph_t *graph)
{
    uint8_t i;

    if (graph == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    g_logged_camera_thread_enter_mask = 0;
    g_logged_camera_first_frame_mask = 0;

    for (i = 0; i < graph->cfg.stream_count && i < IM_VF_CFG_MAX_STREAMS; i++) {
        const im_vf_camera_cfg_t *cfg = &graph->cfg.streams[i].camera;
        im_vf_camera_runtime_t *rt;
        uint32_t stack_size;
        char name[16];
        int ret;

        if (!cfg->enable) {
            continue;
        }

        ret = im_vf_camera_open(graph, cfg);
        if (ret != IM_VF_OK) {
            return ret;
        }

        rt = &graph->cameras[cfg->camera_id];
        if (rt->running) {
            continue;
        }
        if (!rt->thread_exited) {
            return IM_VF_ERR_BUSY;
        }
        if (rt->thread != NULL) {
            if (os_thread_detach(rt->thread) != 0) {
                return IM_VF_ERR_DRIVER;
            }
            rt->thread = NULL;
        }

        ret = rt->backend_ops->start(rt->camera_dev);
        if (ret != IM_VF_OK) {
            (void)rt->backend_ops->stop(rt->camera_dev);
            return ret;
        }

        /* Legacy SDK fills buffer layout fields during stream-on. */
        if (rt->backend_ops->get_info == NULL) {
            (void)rt->backend_ops->stop(rt->camera_dev);
            return IM_VF_ERR_DRIVER;
        }
        ret = rt->backend_ops->get_info(rt->camera_dev, &rt->camera_info);
        if (ret != IM_VF_OK) {
            (void)rt->backend_ops->stop(rt->camera_dev);
            return ret;
        }

        rt->running = true;
        rt->thread_exited = false;
        stack_size = (cfg->thread_stack_kb ? cfg->thread_stack_kb : 16) * 1024U;
        snprintf(name, sizeof(name), "imvf_cam%d", cfg->camera_id);
        rt->thread = os_thread_create(name, stack_size, im_vf_camera_thread, rt);
        if (rt->thread == NULL) {
            rt->running = false;
            rt->thread_exited = true;
            (void)rt->backend_ops->stop(rt->camera_dev);
            return IM_VF_ERR_NO_MEMORY;
        }
    }

    return IM_VF_OK;
}

int im_vf_camera_stop_all(im_vf_graph_t *graph)
{
    uint8_t i;
    int ret = IM_VF_OK;
    uint32_t waited_ms = 0;
    bool pending;

    if (graph == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    /*
     * Phase 1:
     * Publish the stop request for all cameras before waiting.
     * Backend stop is deferred until display and RAW consumers quiesce.
     */
    for (i = 0; i < IM_VF_CFG_MAX_CAMERAS; i++) {
        im_vf_camera_runtime_t *rt = &graph->cameras[i];

        if (!rt->opened) {
            continue;
        }

        rt->running = false;
    }

    /*
     * Phase 2:
     * Wait for all capture threads with one global deadline.
     */
    for (;;) {
        pending = false;

        for (i = 0; i < IM_VF_CFG_MAX_CAMERAS; i++) {
            im_vf_camera_runtime_t *rt = &graph->cameras[i];

            if (rt->opened && !rt->thread_exited) {
                pending = true;
                break;
            }
        }

        if (!pending || waited_ms >= IM_VF_CAMERA_STOP_WAIT_MS) {
            break;
        }

        os_msleep(IM_VF_CAMERA_STOP_POLL_MS);
        waited_ms += IM_VF_CAMERA_STOP_POLL_MS;
    }

    /* Detach exited threads; the OS owns their remaining exit cleanup. */
    for (i = 0; i < IM_VF_CFG_MAX_CAMERAS; i++) {
        im_vf_camera_runtime_t *rt = &graph->cameras[i];

        if (!rt->opened) {
            continue;
        }
        if (!rt->thread_exited) {
            IM_LOGE("im_vf camera[%d] stop timeout, waited=%u ms\n",
                    rt->camera_id,
                    (unsigned int)waited_ms);
            ret = IM_VF_ERR_TIMEOUT;
            continue;
        }
        if (rt->thread != NULL) {
            if (os_thread_detach(rt->thread) != 0) {
                if (ret == IM_VF_OK) {
                    ret = IM_VF_ERR_DRIVER;
                }
                continue;
            }
            rt->thread = NULL;
        }
    }

    return ret;
}

int im_vf_camera_backend_stop_all(im_vf_graph_t *graph)
{
    uint8_t i;
    uint8_t n;

    /* First inspect every camera, so BUSY never partially resets a graph. */
    for (i = 0; i < IM_VF_CFG_MAX_CAMERAS; i++) {
        im_vf_camera_runtime_t *rt = &graph->cameras[i];
        bool busy = false;

        if (!rt->opened) {
            continue;
        }
        if (!rt->thread_exited) {
            return IM_VF_ERR_BUSY;
        }
        os_mutex_lock(&rt->lock);
        for (n = 0; n < IM_VF_CFG_CAMERA_DESC_DEPTH; n++) {
            im_vf_frame_t *frame = &rt->raw_desc[n];
            if (rt->raw_desc_in_use[n] && frame->ref_cnt == 0 && frame->priv) {
                if (rt->backend_ops->put_frame(rt->camera_dev, frame->priv) == IM_VF_OK) {
                    frame->priv = NULL;
                    rt->raw_desc_in_use[n] = 0;
                }
            }
            if (rt->raw_desc_in_use[n]) {
                busy = true;
            }
        }
        os_mutex_unlock(&rt->lock);
        if (busy) {
            return IM_VF_ERR_BUSY;
        }
    }
    for (i = 0; i < IM_VF_CFG_MAX_CAMERAS; i++) {
        im_vf_camera_runtime_t *rt = &graph->cameras[i];

        if (rt->opened && rt->backend_ops->stop) {
            int ret = rt->backend_ops->stop(rt->camera_dev);

            if (ret != IM_VF_OK) {
                return ret;
            }
        }
    }
    return IM_VF_OK;
}

int im_vf_camera_close_all(im_vf_graph_t *graph)
{
    uint8_t i;
    int ret;

    if (!graph) {
        return IM_VF_ERR_INVALID_ARG;
    }
    ret = im_vf_camera_backend_stop_all(graph);
    if (ret != IM_VF_OK) {
        return ret;
    }
    for (i = 0; i < IM_VF_CFG_MAX_CAMERAS; i++) {
        im_vf_camera_runtime_t *rt = &graph->cameras[i];

        if (!rt->opened) {
            continue;
        }
        ret = rt->backend_ops->close(rt->camera_dev);
        if (ret != IM_VF_OK) {
            return ret;
        }
        os_mutex_uninit(&rt->lock);
        memset(rt, 0, sizeof(*rt));
    }
    return IM_VF_OK;
}

int im_vf_camera_query_info(im_vf_graph_t *graph, uint8_t camera_id,
                            im_vf_camera_info_t *info_out)
{
    if (graph == NULL || info_out == NULL ||
        camera_id >= IM_VF_CFG_MAX_CAMERAS) {
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&graph->lock);
    if (!graph->cameras[camera_id].opened) {
        os_mutex_unlock(&graph->lock);
        return IM_VF_ERR_BAD_STATE;
    }
    *info_out = graph->cameras[camera_id].camera_info;
    os_mutex_unlock(&graph->lock);
    return IM_VF_OK;
}

void *im_vf_camera_get_handle(im_vf_graph_t *graph, uint8_t camera_id)
{
    void *camera = NULL;

    if (graph == NULL || camera_id >= IM_VF_CFG_MAX_CAMERAS) {
        return NULL;
    }

    os_mutex_lock(&graph->lock);
    if (graph->cameras[camera_id].opened) {
        camera = graph->cameras[camera_id].camera_dev;
    }
    os_mutex_unlock(&graph->lock);

    return camera;
}

const void *im_vf_camera_get_info(im_vf_graph_t *graph, uint8_t camera_id)
{
    const void *info = NULL;

    if (graph == NULL || camera_id >= IM_VF_CFG_MAX_CAMERAS) {
        return NULL;
    }

    os_mutex_lock(&graph->lock);
    if (graph->cameras[camera_id].opened &&
        graph->cameras[camera_id].backend_ops != NULL &&
        graph->cameras[camera_id].backend_ops->get_legacy_info != NULL) {
        info = graph->cameras[camera_id].backend_ops->get_legacy_info(
            graph->cameras[camera_id].camera_dev);
    }
    os_mutex_unlock(&graph->lock);

    return info;
}
